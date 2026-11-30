#include "eparticletextures.h"

#include <cmath>
#include <algorithm>

namespace {
    bool gTried = false;
    SDL_Texture* gBlend = nullptr;
    SDL_Texture* gAdd = nullptr;

    // atlas layout, 1+ px of transparent padding around every shape
    // so linear filtering never bleeds between them
    const int sAtlasW = 128;
    const int sAtlasH = 64;
    const SDL_Rect sRects[] = {
        {0, 0, 64, 64},   // softDisc
        {66, 2, 16, 16},  // spark
        {106, 2, 8, 40},  // streak
        {86, 2, 16, 16},  // flake
    };

    void setPixel(SDL_Surface* const s, const int x, const int y,
                  const double a) {
        auto row = static_cast<Uint8*>(s->pixels) + y*s->pitch;
        auto px = reinterpret_cast<Uint32*>(row) + x;
        const Uint8 alpha = static_cast<Uint8>(
                                std::clamp(a, 0., 1.)*255. + 0.5);
        *px = SDL_MapRGBA(s->format, 255, 255, 255, alpha);
    }

    // f(nx, ny) gets coordinates normalized to [-1, 1]
    template <typename F>
    void fillShape(SDL_Surface* const s, const SDL_Rect& r, const F& f) {
        for(int y = 0; y < r.h; y++) {
            for(int x = 0; x < r.w; x++) {
                const double nx = 2.*(x + 0.5)/r.w - 1.;
                const double ny = 2.*(y + 0.5)/r.h - 1.;
                setPixel(s, r.x + x, r.y + y, f(nx, ny));
            }
        }
    }

    SDL_Surface* createAtlas() {
        const auto s = SDL_CreateRGBSurfaceWithFormat(
                           0, sAtlasW, sAtlasH, 32, SDL_PIXELFORMAT_RGBA32);
        if(!s) return nullptr;
        SDL_LockSurface(s);
        for(int y = 0; y < sAtlasH; y++) {
            for(int x = 0; x < sAtlasW; x++) {
                setPixel(s, x, y, 0.);
            }
        }
        // soft gaussian puff, fades to zero at the edge
        fillShape(s, sRects[0], [](const double x, const double y) {
            const double d2 = x*x + y*y;
            if(d2 >= 1.) return 0.;
            const double g = std::exp(-d2*3.2);
            const double edge = 1. - d2;
            return g*edge*edge;
        });
        // spark: bright core, quick falloff
        fillShape(s, sRects[1], [](const double x, const double y) {
            const double d = std::sqrt(x*x + y*y);
            if(d >= 1.) return 0.;
            return std::pow(1. - d, 2.2);
        });
        // streak: thin vertical line fading at both ends
        fillShape(s, sRects[2], [](const double x, const double y) {
            const double ax = std::abs(x);
            if(ax >= 1.) return 0.;
            const double across = std::pow(1. - ax, 1.5);
            const double along = 1. - std::pow(std::abs(y), 2.);
            return across*std::max(0., along);
        });
        // flake: soft disc with a firmer body
        fillShape(s, sRects[3], [](const double x, const double y) {
            const double d = std::sqrt(x*x + y*y);
            if(d >= 1.) return 0.;
            return std::clamp((1. - d)*2.2, 0., 1.);
        });
        SDL_UnlockSurface(s);
        return s;
    }

    SDL_Texture* upload(SDL_Renderer* const r, SDL_Surface* const s,
                        const SDL_BlendMode mode) {
        const auto tex = SDL_CreateTextureFromSurface(r, s);
        if(!tex) return nullptr;
        SDL_SetTextureBlendMode(tex, mode);
        SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear);
        return tex;
    }
}

bool eParticleTextures::ensure(SDL_Renderer* const r) {
    if(gBlend && gAdd) return true;
    if(gTried) return false;
    gTried = true;
    const auto s = createAtlas();
    if(!s) return false;
    gBlend = upload(r, s, SDL_BLENDMODE_BLEND);
    gAdd = upload(r, s, SDL_BLENDMODE_ADD);
    SDL_FreeSurface(s);
    return gBlend && gAdd;
}

SDL_Texture* eParticleTextures::blendTexture() {
    return gBlend;
}

SDL_Texture* eParticleTextures::addTexture() {
    return gAdd;
}

const SDL_Rect& eParticleTextures::rect(const eParticleShape s) {
    return sRects[static_cast<int>(s)];
}
