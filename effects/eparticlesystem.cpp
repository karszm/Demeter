#include "eparticlesystem.h"

#include <cmath>
#include <algorithm>

#include "eparticleemitters.h"
#include "widgets/epainter.h"
#include "buildings/ebuilding.h"
#include "characters/echaracter.h"
#include "engine/etile.h"

int eParticleSystem::sDrawCount = 0;

namespace {
    const int sCaps[3] = {800, 2000, 4000};
    const double sDensityMults[3] = {0.5, 1., 1.6};
    const int sMaxRuins = 32;
    const double sRuinSmokeMs = 10000.;
}

eParticleSystem::eParticleSystem() :
    mRng(std::random_device{}()) {
    mParticles.reserve(sCaps[1]);
}

void eParticleSystem::clear() {
    mParticles.clear();
    mRuins.clear();
    for(const int key : mTouched) mHead[key] = -1;
    mTouched.clear();
    mFireTiles.clear();
    mHasDir = false;
}

double eParticleSystem::rnd(const double a, const double b) {
    std::uniform_real_distribution<double> d(a, b);
    return d(mRng);
}

int eParticleSystem::spawnCount(const double ratePerS) {
    const double x = ratePerS*mDtS*mDensityMult;
    if(x <= 0.) return 0;
    int n = static_cast<int>(x);
    if(rnd(0., 1.) < x - n) n++;
    return n;
}

int eParticleSystem::bucketKey(const int rtx, const int rty) const {
    if(rtx < 0 || rty < 0) return -1;
    if(rtx >= mBucketDim || rty >= mBucketDim) return -1;
    return rty*mBucketDim + rtx;
}

void eParticleSystem::link(const int id) {
    auto& pt = mParticles[id];
    const int key = bucketKey(pt.fRTX, pt.fRTY);
    if(key < 0) {
        pt.fNext = -1;
        return;
    }
    int& head = mHead[key];
    if(head < 0) mTouched.push_back(key);
    pt.fNext = head;
    head = id;
}

void eParticleSystem::beginFrame(const eFrameParams& p) {
    const bool dirChanged = mHasDir && mDir != p.fDir;
    const bool sizeChanged = mBoardW != p.fBoardW || mBoardH != p.fBoardH;
    if(dirChanged || sizeChanged) clear();
    mHasDir = true;
    mDir = p.fDir;
    mBoardW = p.fBoardW;
    mBoardH = p.fBoardH;
    const int dim = std::max(p.fBoardW, p.fBoardH) + 2;
    if(dim != mBucketDim) {
        mBucketDim = dim;
        mHead.assign(dim*dim, -1);
        mTouched.clear();
    }

    const int density = std::clamp(p.fDensity, 0, 2);
    mCap = sCaps[density];
    mDensityMult = sDensityMults[density];
    mTileH = std::max(1, p.fTileH);
    mSimRunning = p.fSimRunning;

    mDtS = std::max(0., p.fDtMs)/1000.;
    mTimeMs += std::max(0., p.fDtMs);

    // remove dead particles
    for(int i = 0; i < static_cast<int>(mParticles.size()); i++) {
        const auto& pt = mParticles[i];
        const double ageS = (mTimeMs - pt.fBirthMs)/1000.;
        if(ageS < pt.fLifeS) continue;
        mParticles[i] = mParticles.back();
        mParticles.pop_back();
        i--;
    }

    // rebuild the tile buckets
    for(const int key : mTouched) mHead[key] = -1;
    mTouched.clear();
    for(int i = 0; i < static_cast<int>(mParticles.size()); i++) {
        link(i);
    }

    mFireTiles.clear();

    // slowly changing wind, shared by all smoke columns
    if(mTimeMs >= mWindChangeMs) {
        mWindTarget = rnd(-0.35, 0.35);
        mWindChangeMs = mTimeMs + rnd(8000., 16000.);
    }
    const double windK = std::min(1., mDtS*0.3);
    mWind += (mWindTarget - mWind)*windK;

    // smoke from fresh ruins
    for(int i = 0; i < static_cast<int>(mRuins.size()); i++) {
        const auto& r = mRuins[i];
        if(mTimeMs >= r.fEndMs) {
            mRuins[i] = mRuins.back();
            mRuins.pop_back();
            i--;
            continue;
        }
        const double k = (mTimeMs - r.fStartMs)/(r.fEndMs - r.fStartMs);
        // strong at first, dying out slowly
        const double rate = (7. + 6.*r.fSpan)*std::pow(1. - k, 0.7);
        const int n = spawnCount(rate);
        for(int j = 0; j < n; j++) {
            const double hw = 0.5*r.fSpan;
            spawn(eParticleKind::ruinSmoke,
                  r.fAX + rnd(-hw, hw), r.fAY + rnd(-0.25*hw, 0.25*hw),
                  r.fRTX, r.fRTY);
        }
    }
}

eParticleSystem::eParticle* eParticleSystem::spawn(
        const eParticleKind k, const double ax, const double ay,
        const int rtx, const int rty) {
    if(static_cast<int>(mParticles.size()) >= mCap) return nullptr;
    const int id = mParticles.size();
    auto& pt = mParticles.emplace_back();
    pt.fBirthMs = mTimeMs;
    pt.fAX = ax;
    pt.fAY = ay;
    pt.fU0 = 0.f;
    pt.fV0 = 0.f;
    pt.fVU = 0.f;
    pt.fVV = 0.f;
    pt.fG = 0.f;
    pt.fWind = 0.f;
    pt.fSwayAmp = 0.f;
    pt.fSwayFreq = 0.f;
    pt.fPhase = rnd(0., 6.2832);
    pt.fFadeIn = 0.f;
    pt.fShape = eParticleShape::softDisc;
    pt.fAdd = false;
    pt.fFlicker = false;
    pt.fRTX = rtx;
    pt.fRTY = rty;

    const auto gray = [&](const int a, const int b) {
        const Uint8 v = static_cast<Uint8>(rnd(a, b));
        pt.fR = v;
        pt.fGr = v;
        pt.fB = static_cast<Uint8>(std::max(0, v - 6));
    };

    switch(k) {
    case eParticleKind::smoke: {
        pt.fLifeS = rnd(2.6, 4.2);
        pt.fU0 = rnd(-0.06, 0.06);
        pt.fVU = rnd(-0.05, 0.05);
        pt.fVV = rnd(0.6, 0.8);
        pt.fG = 0.08f;
        pt.fWind = 1.f;
        pt.fSwayAmp = rnd(0.03, 0.07);
        pt.fSwayFreq = rnd(1.0, 1.8);
        pt.fS0 = rnd(0.35, 0.45);
        pt.fS1 = rnd(1.3, 1.7);
        pt.fFadeIn = 0.12f;
        gray(110, 140);
        pt.fA0 = static_cast<Uint8>(rnd(110, 140));
    } break;
    case eParticleKind::fireSmoke: {
        pt.fLifeS = rnd(3.8, 5.8);
        pt.fU0 = rnd(-0.2, 0.2);
        pt.fVU = rnd(-0.1, 0.1);
        pt.fVV = rnd(1.0, 1.35);
        pt.fG = 0.1f;
        pt.fWind = 1.f;
        pt.fSwayAmp = rnd(0.05, 0.11);
        pt.fSwayFreq = rnd(0.7, 1.3);
        pt.fS0 = rnd(0.6, 0.8);
        pt.fS1 = rnd(2.6, 3.3);
        pt.fFadeIn = 0.08f;
        gray(30, 60);
        pt.fA0 = static_cast<Uint8>(rnd(185, 225));
    } break;
    case eParticleKind::ruinSmoke: {
        pt.fLifeS = rnd(3.0, 4.6);
        pt.fU0 = rnd(-0.1, 0.1);
        pt.fVU = rnd(-0.08, 0.08);
        pt.fVV = rnd(0.6, 0.85);
        pt.fG = 0.06f;
        pt.fWind = 1.f;
        pt.fSwayAmp = rnd(0.04, 0.09);
        pt.fSwayFreq = rnd(0.8, 1.4);
        pt.fS0 = rnd(0.5, 0.65);
        pt.fS1 = rnd(1.9, 2.5);
        pt.fFadeIn = 0.1f;
        gray(55, 85);
        pt.fA0 = static_cast<Uint8>(rnd(150, 185));
    } break;
    case eParticleKind::steam: {
        pt.fLifeS = rnd(1.4, 2.2);
        pt.fU0 = rnd(-0.08, 0.08);
        pt.fVU = rnd(-0.05, 0.05);
        pt.fVV = rnd(0.6, 0.8);
        pt.fG = 0.05f;
        pt.fWind = 1.f;
        pt.fSwayAmp = rnd(0.02, 0.05);
        pt.fSwayFreq = rnd(1.5, 2.5);
        pt.fS0 = rnd(0.28, 0.35);
        pt.fS1 = rnd(0.8, 1.0);
        pt.fFadeIn = 0.1f;
        pt.fR = 235;
        pt.fGr = 238;
        pt.fB = 242;
        pt.fA0 = static_cast<Uint8>(rnd(70, 95));
    } break;
    case eParticleKind::sparks: {
        pt.fLifeS = rnd(0.35, 0.8);
        pt.fU0 = rnd(-0.08, 0.08);
        pt.fVU = rnd(-0.7, 0.7);
        pt.fVV = rnd(1.6, 2.6);
        pt.fG = 5.5f;
        pt.fWind = 0.2f;
        pt.fS0 = rnd(0.18, 0.24);
        pt.fS1 = pt.fS0*0.6f;
        pt.fShape = eParticleShape::spark;
        pt.fAdd = true;
        pt.fR = 255;
        pt.fGr = static_cast<Uint8>(rnd(185, 220));
        pt.fB = static_cast<Uint8>(rnd(90, 120));
        pt.fA0 = 255;
    } break;
    case eParticleKind::embers: {
        pt.fLifeS = rnd(1.0, 2.0);
        pt.fU0 = rnd(-0.2, 0.2);
        pt.fVU = rnd(-0.12, 0.12);
        pt.fVV = rnd(0.7, 1.1);
        pt.fWind = 0.6f;
        pt.fSwayAmp = rnd(0.06, 0.14);
        pt.fSwayFreq = rnd(2.0, 3.5);
        pt.fS0 = rnd(0.13, 0.17);
        pt.fS1 = 0.07f;
        pt.fShape = eParticleShape::spark;
        pt.fAdd = true;
        pt.fFlicker = true;
        pt.fR = 255;
        pt.fGr = static_cast<Uint8>(rnd(110, 150));
        pt.fB = 40;
        pt.fA0 = static_cast<Uint8>(rnd(200, 245));
    } break;
    case eParticleKind::dust: {
        pt.fLifeS = rnd(0.7, 1.3);
        pt.fU0 = rnd(-0.15, 0.15);
        pt.fVU = rnd(-0.25, 0.25);
        pt.fVV = rnd(0.12, 0.25);
        pt.fG = 0.1f;
        pt.fWind = 0.5f;
        pt.fS0 = rnd(0.28, 0.35);
        pt.fS1 = rnd(0.65, 0.8);
        pt.fFadeIn = 0.1f;
        pt.fR = 178;
        pt.fGr = 158;
        pt.fB = 122;
        pt.fA0 = static_cast<Uint8>(rnd(70, 90));
    } break;
    case eParticleKind::buildDust: {
        pt.fLifeS = rnd(0.6, 1.1);
        pt.fU0 = rnd(-0.12, 0.12);
        pt.fVU = rnd(-0.15, 0.15);
        pt.fVV = rnd(0.15, 0.3);
        pt.fG = 0.1f;
        pt.fWind = 0.5f;
        pt.fS0 = rnd(0.18, 0.24);
        pt.fS1 = rnd(0.45, 0.55);
        pt.fFadeIn = 0.1f;
        pt.fR = 192;
        pt.fGr = 182;
        pt.fB = 162;
        pt.fA0 = static_cast<Uint8>(rnd(55, 70));
    } break;
    case eParticleKind::collapseDust: {
        pt.fLifeS = rnd(1.8, 3.2);
        pt.fVU = rnd(-1.1, 1.1);
        pt.fVV = rnd(0.3, 0.9);
        pt.fG = 0.15f;
        pt.fWind = 0.7f;
        pt.fS0 = rnd(0.7, 0.9);
        pt.fS1 = rnd(2.2, 2.9);
        pt.fFadeIn = 0.04f;
        pt.fR = 160;
        pt.fGr = 144;
        pt.fB = 118;
        pt.fA0 = static_cast<Uint8>(rnd(165, 205));
    } break;
    case eParticleKind::godSparks: {
        pt.fLifeS = rnd(0.4, 0.8);
        pt.fVU = rnd(-0.3, 0.3);
        pt.fVV = rnd(-0.3, 0.3);
        pt.fS0 = rnd(0.18, 0.24);
        pt.fS1 = 0.06f;
        pt.fShape = eParticleShape::spark;
        pt.fAdd = true;
        pt.fR = 255;
        pt.fGr = 238;
        pt.fB = static_cast<Uint8>(rnd(150, 200));
        pt.fA0 = 230;
    } break;
    }

    link(id);
    return &pt;
}

void eParticleSystem::emitBuilding(eBuilding* const b,
                                   const SDL_Rect& spriteRect,
                                   const int rtx, const int rty) {
    int n = 0;
    const auto defs = eParticleEmitters::emitters(b->type(), n);
    if(n == 0) return;
    const double intensity = eParticleEmitters::workIntensity(b);
    if(intensity <= 0.) return;
    const double h = mTileH;
    for(int i = 0; i < n; i++) {
        const auto& d = defs[i];
        const int c = spawnCount(d.fRate*intensity);
        if(c == 0) continue;
        const double ax = (spriteRect.x + d.fX*spriteRect.w)/h;
        const double ay = (spriteRect.y + d.fY*spriteRect.h)/h;
        for(int j = 0; j < c; j++) {
            spawn(d.fKind, ax, ay, rtx, rty);
        }
    }
}

void eParticleSystem::emitFire(const eTile* const fireTile,
                               const SDL_Rect& fireRect,
                               const int rtx, const int rty) {
    // fire is drawn for every tile under a building, sometimes more than
    // once per frame; emit once per burning tile and frame
    if(!mFireTiles.insert(fireTile).second) return;
    const double h = mTileH;
    const double cx = (fireRect.x + 0.5*fireRect.w)/h;
    const double topY = (fireRect.y + 0.25*fireRect.h)/h;
    const double midY = (fireRect.y + 0.6*fireRect.h)/h;
    const int ns = spawnCount(8.);
    for(int i = 0; i < ns; i++) {
        spawn(eParticleKind::fireSmoke, cx, topY, rtx, rty);
    }
    const int ne = spawnCount(4.5);
    for(int i = 0; i < ne; i++) {
        spawn(eParticleKind::embers, cx, midY, rtx, rty);
    }
}

void eParticleSystem::emitSanctuaryFire(const SDL_Rect& fireRect,
                                        const int rtx, const int rty) {
    const double h = mTileH;
    const double cx = (fireRect.x + 0.5*fireRect.w)/h;
    const double topY = (fireRect.y + 0.3*fireRect.h)/h;
    const int ne = spawnCount(4.);
    for(int i = 0; i < ne; i++) {
        spawn(eParticleKind::embers, cx, topY, rtx, rty);
    }
    const int ns = spawnCount(0.8);
    for(int i = 0; i < ns; i++) {
        if(const auto pt = spawn(eParticleKind::smoke, cx, topY, rtx, rty)) {
            pt->fA0 = static_cast<Uint8>(pt->fA0*0.6);
        }
    }
}

void eParticleSystem::emitCharacter(const eCharacter* const c,
                                    const double x, const double y,
                                    const int rtx, const int rty) {
    if(!mSimRunning) return;
    if(c->isBoat() || c->dead()) return;
    const auto at = c->actionType();
    double rate = 0.;
    double scale = 1.;
    eParticleKind kind = eParticleKind::dust;
    const bool big = c->isMonster() || c->isGod();
    if(c->fighting()) {
        rate = big ? 6. : 3.;
        scale = big ? 1.8 : 1.;
    } else if(at == eCharacterActionType::walk) {
        if(c->isSoldier()) {
            rate = 1.2;
        } else if(big) {
            rate = 2.5;
            scale = 1.8;
        }
    } else if(at == eCharacterActionType::build ||
              at == eCharacterActionType::buildStanding) {
        rate = 1.5;
        kind = eParticleKind::buildDust;
    }
    if(rate <= 0.) return;
    const int n = spawnCount(rate);
    if(n == 0) return;
    double ux;
    double uy;
    tpToUnits(x, y, ux, uy);
    for(int i = 0; i < n; i++) {
        const auto pt = spawn(kind, ux, uy, rtx, rty);
        if(!pt || scale == 1.) continue;
        pt->fS0 *= scale;
        pt->fS1 *= scale;
        pt->fVU *= scale;
    }
}

void eParticleSystem::emitGodMissile(const double x, const double y,
                                     const int rtx, const int rty) {
    const int n = spawnCount(20.);
    if(n == 0) return;
    double ux;
    double uy;
    tpToUnits(x, y, ux, uy);
    for(int i = 0; i < n; i++) {
        spawn(eParticleKind::godSparks, ux, uy, rtx, rty);
    }
}

void eParticleSystem::collapse(const double ux, const double uy,
                               const int span,
                               const int rtx, const int rty) {
    const int sp = std::max(1, span);
    const int n = static_cast<int>((30 + 18*sp)*mDensityMult);
    const double hw = 0.5*sp;
    for(int i = 0; i < n; i++) {
        const double ox = rnd(-hw, hw);
        const auto pt = spawn(eParticleKind::collapseDust,
                              ux + ox, uy + rnd(-0.25*hw, 0.25*hw),
                              rtx, rty);
        if(!pt) break;
        // push the cloud outwards
        pt->fVU = (ox >= 0 ? 1. : -1.)*std::abs(pt->fVU);
    }
    if(static_cast<int>(mRuins.size()) < sMaxRuins) {
        auto& r = mRuins.emplace_back();
        r.fStartMs = mTimeMs;
        r.fEndMs = mTimeMs + sRuinSmokeMs;
        r.fAX = ux;
        r.fAY = uy;
        r.fSpan = sp;
        r.fRTX = rtx;
        r.fRTY = rty;
    }
}

void eParticleSystem::drawParticle(SDL_Renderer* const r,
                                   SDL_Texture* const tex,
                                   const eParticle& pt,
                                   const double ox, const double oy) const {
    const double t = (mTimeMs - pt.fBirthMs)/1000.;
    const double k = t/pt.fLifeS;
    if(k < 0. || k >= 1.) return;

    double alpha = pt.fA0*(1. - k);
    if(pt.fFadeIn > 0.f && k < pt.fFadeIn) alpha *= k/pt.fFadeIn;
    if(pt.fFlicker) alpha *= 0.65 + 0.35*std::sin(t*22. + pt.fPhase);
    if(alpha < 2.) return;

    const double u = pt.fU0 + pt.fVU*t + mWind*pt.fWind*t +
                     pt.fSwayAmp*std::sin(pt.fSwayFreq*t*6.2832 + pt.fPhase);
    const double v = pt.fV0 + pt.fVV*t - 0.5*pt.fG*t*t;
    const double s = pt.fS0 + (pt.fS1 - pt.fS0)*k;

    const double h = mTileH;
    const float sizePx = static_cast<float>(s*h);
    const float cx = static_cast<float>(ox + (pt.fAX + u)*h);
    const float cy = static_cast<float>(oy + (pt.fAY - v)*h);
    const SDL_FRect dst{cx - 0.5f*sizePx, cy - 0.5f*sizePx, sizePx, sizePx};
    const auto& src = eParticleTextures::rect(pt.fShape);

    SDL_SetTextureColorMod(tex, pt.fR, pt.fGr, pt.fB);
    SDL_SetTextureAlphaMod(tex, static_cast<Uint8>(std::min(255., alpha)));
    SDL_RenderCopyF(r, tex, &src, &dst);
    sDrawCount++;
}

void eParticleSystem::drawTile(const ePainter& p,
                               const int rtx, const int rty) {
    const int key = bucketKey(rtx, rty);
    if(key < 0) return;
    const int head = mHead[key];
    if(head < 0) return;
    const auto r = p.renderer();
    if(!eParticleTextures::ensure(r)) return;
    const double ox = p.x();
    const double oy = p.y();
    // alpha blended first (smoke, dust), additive on top (sparks, embers)
    for(int pass = 0; pass < 2; pass++) {
        const bool add = pass == 1;
        const auto tex = add ? eParticleTextures::addTexture() :
                               eParticleTextures::blendTexture();
        for(int i = head; i >= 0; i = mParticles[i].fNext) {
            const auto& pt = mParticles[i];
            if(pt.fAdd != add) continue;
            drawParticle(r, tex, pt, ox, oy);
        }
    }
}

int eParticleSystem::takeDrawCount() {
    const int c = sDrawCount;
    sDrawCount = 0;
    return c;
}
