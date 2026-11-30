#ifndef EPARTICLETEXTURES_H
#define EPARTICLETEXTURES_H

#include <SDL2/SDL.h>

// Procedurally generated particle sprites (no such sprites exist in the
// original game data). One small white atlas is generated on first use and
// uploaded twice: once with alpha blending (smoke, dust, steam, rain, snow)
// and once with additive blending (sparks, embers).
//
// The textures belong to the particle system only, so alpha and color mods
// can be changed freely (unlike the game's shared sprite atlases).
enum class eParticleShape : int {
    softDisc, spark, streak, flake
};

namespace eParticleTextures {
    // Creates the textures on first call. Returns false if that failed.
    bool ensure(SDL_Renderer* const r);

    SDL_Texture* blendTexture();
    SDL_Texture* addTexture();
    const SDL_Rect& rect(const eParticleShape s);
}

#endif // EPARTICLETEXTURES_H
