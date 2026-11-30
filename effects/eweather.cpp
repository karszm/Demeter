#include "eweather.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <algorithm>

#include "eparticletextures.h"
#include "eparticlesystem.h"
#include "engine/edate.h"
#include "widgets/epainter.h"

namespace {
    const int sCaps[3] = {250, 600, 1200};
    const double sDensityMults[3] = {0.5, 1., 1.6};
    const double sRampUpPerS = 1./5.;
    const double sRampDownPerS = 1./8.;
    const double sMeltS = 0.3;

    enum class eForced { notForced, off, rain, snow };

    eForced forcedWeather() {
        static const eForced f = []() {
            const char* const env = std::getenv("EZEUS_WEATHER");
            if(!env) return eForced::notForced;
            const std::string s(env);
            if(s == "rain") return eForced::rain;
            if(s == "snow") return eForced::snow;
            if(s == "off") return eForced::off;
            return eForced::notForced;
        }();
        return f;
    }

    uint32_t hash(uint32_t x) {
        x ^= x >> 16;
        x *= 0x7feb352dU;
        x ^= x >> 15;
        x *= 0x846ca68bU;
        x ^= x >> 16;
        return x;
    }
}

eWeather::eWeather() :
    mRng(std::random_device{}()) {}

double eWeather::rnd(const double a, const double b) {
    std::uniform_real_distribution<double> d(a, b);
    return d(mRng);
}

void eWeather::clear() {
    mDrops.clear();
    mType = eType::none;
    mIntensity = 0.;
    mHasCam = false;
}

void eWeather::target(const eDate& date, eType& type, double& intensity) {
    const int month = static_cast<int>(date.month());
    // chance [%] of rain per 10 day window, january first
    static const int sChance[12] = {30, 30, 15, 15, 3, 3,
                                    3, 3, 3, 15, 30, 30};
    const uint32_t key = static_cast<uint32_t>(date.year())*12u +
                         static_cast<uint32_t>(month);
    const uint32_t h = hash(key*4u + static_cast<uint32_t>(date.day()/10));
    if(static_cast<int>(h % 100) >= sChance[month]) {
        type = eType::none;
        intensity = 0.;
        return;
    }
    const bool winter = month == 0 || month == 1 || month == 11;
    const bool snow = winter && static_cast<int>((h >> 8) % 100) < 35;
    type = snow ? eType::snow : eType::rain;
    intensity = 0.55 + ((h >> 16) % 45)/100.;
}

void eWeather::resetDrop(eDrop& d, const bool anywhere) {
    const double w = mViewW;
    const double h = mViewH;
    const double s = mScale;
    d.fAge = 0.f;
    d.fMelt = -1.f;
    d.fPhase = rnd(0., 6.2832);
    d.fGroundY = rnd(0.12*h, 1.05*h);
    if(mType == eType::snow) {
        d.fSize = rnd(3., 6.5)*s;
        d.fVY = rnd(35., 70.)*s;
        d.fVX = mWindX*0.25*s;
        d.fAlpha = rnd(170., 230.);
    } else {
        d.fSize = rnd(16., 28.)*s;
        d.fVY = rnd(850., 1050.)*s;
        d.fVX = mWindX*s;
        d.fAlpha = rnd(90., 140.);
    }
    d.fX = rnd(0., w);
    if(anywhere) {
        d.fY = rnd(-0.1*h, d.fGroundY);
    } else {
        d.fY = -d.fSize - rnd(0., 0.25*h);
    }
}

void eWeather::update(const eFrameParams& p) {
    eType wantType = eType::none;
    double wantIntensity = 0.;
    const auto f = forcedWeather();
    if(!p.fDate || f == eForced::off) {
        wantType = eType::none;
    } else if(f == eForced::rain) {
        wantType = eType::rain;
        wantIntensity = 1.;
    } else if(f == eForced::snow) {
        wantType = eType::snow;
        wantIntensity = 1.;
    } else {
        target(*p.fDate, wantType, wantIntensity);
    }

    const double dtS = std::max(0., p.fDtMs)/1000.;
    // switch type only after the previous weather has faded out
    if(wantType != mType && mIntensity > 0.) {
        mIntensity = std::max(0., mIntensity - sRampDownPerS*dtS);
    } else {
        if(wantType != mType) {
            mType = wantType;
            mDrops.clear();
            mWindX = rnd(-140., 140.);
        }
        if(mIntensity < wantIntensity) {
            mIntensity = std::min(wantIntensity,
                                  mIntensity + sRampUpPerS*dtS);
        } else {
            mIntensity = std::max(wantIntensity,
                                  mIntensity - sRampDownPerS*dtS);
        }
    }

    const bool resized = p.fViewW != mViewW || p.fViewH != mViewH;
    mViewW = p.fViewW;
    mViewH = p.fViewH;
    mScale = std::max(1., mViewH/720.);
    if(resized) mDrops.clear();

    if(mType == eType::none || mIntensity <= 0. ||
       mViewW <= 0 || mViewH <= 0) {
        mDrops.clear();
        mWanted = 0;
        mHasCam = p.fViewW > 0;
        mCamX = p.fCamX;
        mCamY = p.fCamY;
        return;
    }

    const int density = std::clamp(p.fDensity, 0, 2);
    const double area = (double(mViewW)*mViewH)/(1280.*720.);
    const double base = mType == eType::snow ? 320. : 480.;
    mWanted = std::min(sCaps[density],
                       static_cast<int>(base*area*mIntensity*
                                        sDensityMults[density]));

    // drops move with the map when it is scrolled
    const float camDX = mHasCam ? p.fCamX - mCamX : 0;
    const float camDY = mHasCam ? p.fCamY - mCamY : 0;
    mHasCam = true;
    mCamX = p.fCamX;
    mCamY = p.fCamY;

    const float w = mViewW;
    const float h = mViewH;
    for(int i = 0; i < static_cast<int>(mDrops.size()); i++) {
        auto& d = mDrops[i];
        d.fAge += dtS;
        d.fX += camDX;
        d.fY += camDY;
        d.fGroundY += camDY;
        if(d.fX < 0.f) d.fX += w*(1 + std::floor(-d.fX/w));
        if(d.fX >= w) d.fX = std::fmod(d.fX, w);

        bool reset = false;
        if(mType == eType::snow) {
            if(d.fMelt >= 0.f) {
                d.fMelt += dtS;
                reset = d.fMelt >= sMeltS;
            } else {
                const double sway = 14.*mScale*std::cos(d.fAge*1.6 + d.fPhase);
                d.fX += (d.fVX + sway)*dtS;
                d.fY += d.fVY*dtS;
                if(d.fY >= d.fGroundY) d.fMelt = 0.f;
            }
        } else {
            d.fX += d.fVX*dtS;
            d.fY += d.fVY*dtS;
            reset = d.fY >= d.fGroundY;
        }
        if(d.fY > h + 2*d.fSize || d.fGroundY < -h) reset = true;
        if(!reset) continue;
        if(static_cast<int>(mDrops.size()) > mWanted) {
            mDrops[i] = mDrops.back();
            mDrops.pop_back();
            i--;
            continue;
        }
        resetDrop(d, false);
    }

    // new drops appear anywhere when the weather starts (they fade in),
    // and at the top otherwise
    const bool starting = mDrops.empty();
    const int add = mWanted - static_cast<int>(mDrops.size());
    const int maxAdd = starting ? add : std::max(1, mWanted/20);
    for(int i = 0; i < std::min(add, maxAdd); i++) {
        auto& d = mDrops.emplace_back();
        resetDrop(d, true);
    }
}

void eWeather::draw(const ePainter& p, const int originX,
                    const int originY) {
    if(mType == eType::none || mIntensity <= 0.) return;
    if(mViewW <= 0 || mViewH <= 0) return;
    const auto r = p.renderer();

    // darken (rain) or slightly haze (snow) the map
    {
        SDL_BlendMode oldMode;
        SDL_GetRenderDrawBlendMode(r, &oldMode);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        Uint8 cr, cg, cb, ca;
        SDL_GetRenderDrawColor(r, &cr, &cg, &cb, &ca);
        if(mType == eType::rain) {
            SDL_SetRenderDrawColor(r, 20, 30, 50,
                                   static_cast<Uint8>(40*mIntensity));
        } else {
            SDL_SetRenderDrawColor(r, 200, 210, 230,
                                   static_cast<Uint8>(18*mIntensity));
        }
        const SDL_Rect rect{originX, originY, mViewW, mViewH};
        SDL_RenderFillRect(r, &rect);
        SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
        SDL_SetRenderDrawBlendMode(r, oldMode);
    }

    if(!eParticleTextures::ensure(r)) return;
    const auto tex = eParticleTextures::blendTexture();
    const bool snow = mType == eType::snow;
    const auto& src = eParticleTextures::rect(snow ? eParticleShape::flake :
                                                     eParticleShape::streak);
    if(snow) {
        SDL_SetTextureColorMod(tex, 255, 255, 255);
    } else {
        SDL_SetTextureColorMod(tex, 175, 195, 225);
    }
    const double angle = snow ? 0. :
                         -std::atan2(mWindX, 950.)*57.29578;
    int drawn = 0;
    for(const auto& d : mDrops) {
        double a = d.fAlpha;
        if(d.fAge < 0.25f) a *= d.fAge/0.25;
        if(d.fMelt >= 0.f) a *= std::max(0., 1. - d.fMelt/sMeltS);
        if(a < 2.) continue;
        SDL_SetTextureAlphaMod(tex, static_cast<Uint8>(std::min(255., a)));
        if(snow) {
            // melting flakes flatten a bit
            const float s = d.fSize;
            const float sh = d.fMelt >= 0.f ?
                                 s*(1.f - 0.5f*d.fMelt/sMeltS) : s;
            const SDL_FRect dst{originX + d.fX - 0.5f*s,
                                originY + d.fY - sh, s, sh};
            SDL_RenderCopyF(r, tex, &src, &dst);
        } else {
            const float w = 2.f*static_cast<float>(mScale);
            const SDL_FRect dst{originX + d.fX - 0.5f*w,
                                originY + d.fY - d.fSize, w, d.fSize};
            const SDL_FPoint center{0.5f*w, d.fSize};
            SDL_RenderCopyExF(r, tex, &src, &dst, angle, &center,
                              SDL_FLIP_NONE);
        }
        drawn++;
    }
    eParticleSystem::addDrawCount(drawn);
}
