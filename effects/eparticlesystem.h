#ifndef EPARTICLESYSTEM_H
#define EPARTICLESYSTEM_H

#include <vector>
#include <random>
#include <unordered_set>

#include <SDL2/SDL.h>

#include "eparticletextures.h"

class ePainter;
class eBuilding;
class eCharacter;
class eTile;
enum class eWorldDirection;

// Purely visual particles: smoke, sparks, embers, dust, steam.
//
// Rules:
// - never changes game state, never uses eRand (own RNG), nothing is saved,
// - particles are emitted only from objects the renderer is drawing anyway
//   (so only in the visible area) and drawn per tile, right after the tile's
//   building, which keeps the painter's algorithm occlusion correct,
// - motion is analytic (position is a function of age), so it is smooth at
//   any frame rate and needs no per step update or interpolation,
// - time runs in real time (independent of game speed) and keeps running
//   while paused, like building and fire animations do.
//
// Positions are stored in "screen units": map-local pixels (painter origin
// at the map origin, camera excluded) divided by the tile height. They don't
// depend on the tile size; they do depend on the map direction, so all
// particles are cleared when the map is rotated.
enum class eParticleKind : int {
    smoke,
    fireSmoke,
    ruinSmoke,
    steam,
    sparks,
    embers,
    dust,
    buildDust,
    collapseDust,
    godSparks
};

class eParticleSystem {
public:
    eParticleSystem();

    struct eFrameParams {
        double fDtMs = 0.;
        eWorldDirection fDir;
        int fBoardW = 0;
        int fBoardH = 0;
        int fTileH = 30;
        int fDensity = 1;          // 0 low, 1 normal, 2 high
        bool fSimRunning = true;   // false when paused or a dialog is open
    };

    void clear();
    void beginFrame(const eFrameParams& p);

    // Tile painter coordinates (as used by eTilePainter) to screen units.
    static void tpToUnits(const double x, const double y,
                          double& ux, double& uy) {
        ux = x - y;
        uy = 0.5*(x + y);
    }

    // spriteRect: painter-local pixel rect of the building's main texture
    void emitBuilding(eBuilding* const b, const SDL_Rect& spriteRect,
                      const int rtx, const int rty);
    // fireRect: painter-local pixel rect of one fire sprite
    void emitFire(const eTile* const fireTile, const SDL_Rect& fireRect,
                  const int rtx, const int rty);
    void emitSanctuaryFire(const SDL_Rect& fireRect,
                           const int rtx, const int rty);
    // x, y: tile painter coordinates of the character's ground position
    void emitCharacter(const eCharacter* const c,
                       const double x, const double y,
                       const int rtx, const int rty);
    // x, y: tile painter coordinates of the missile
    void emitGodMissile(const double x, const double y,
                        const int rtx, const int rty);
    // ux, uy: ground center in screen units; span: building size in tiles
    void collapse(const double ux, const double uy, const int span,
                  const int rtx, const int rty);

    void drawTile(const ePainter& p, const int rtx, const int rty);

    // Particles (and weather drops) drawn since the last call.
    static int takeDrawCount();
    static void addDrawCount(const int n) { sDrawCount += n; }
private:
    struct eParticle {
        double fBirthMs;
        float fLifeS;
        float fAX, fAY;          // anchor, screen units
        float fU0, fV0;          // start offset (right, up)
        float fVU, fVV;          // velocity, units/s
        float fG;                // gravity (pulls v down), units/s^2
        float fWind;             // how much the wind moves it
        float fSwayAmp, fSwayFreq, fPhase;
        float fS0, fS1;          // size, units
        float fFadeIn;           // fraction of life
        Uint8 fR, fGr, fB, fA0;
        eParticleShape fShape;
        bool fAdd;
        bool fFlicker;
        int fRTX, fRTY;          // anchor tile (rotated)
        int fNext;               // next particle in the same tile bucket
    };

    struct eRuinSource {
        double fStartMs;
        double fEndMs;
        float fAX, fAY;
        float fSpan;
        int fRTX, fRTY;
    };

    double rnd(const double a, const double b);
    int spawnCount(const double ratePerS);
    eParticle* spawn(const eParticleKind k,
                     const double ax, const double ay,
                     const int rtx, const int rty);
    int bucketKey(const int rtx, const int rty) const;
    void link(const int id);
    void drawParticle(SDL_Renderer* const r, SDL_Texture* const tex,
                      const eParticle& pt, const double ox,
                      const double oy) const;

    std::minstd_rand mRng;

    double mTimeMs = 0.;
    double mDtS = 0.;
    double mDensityMult = 1.;
    int mCap = 1500;
    int mTileH = 30;
    bool mSimRunning = true;

    bool mHasDir = false;
    eWorldDirection mDir;
    int mBoardW = 0;
    int mBoardH = 0;

    double mWind = 0.;
    double mWindTarget = 0.;
    double mWindChangeMs = 0.;

    std::vector<eParticle> mParticles;
    std::vector<eRuinSource> mRuins;

    int mBucketDim = 0;
    std::vector<int> mHead;
    std::vector<int> mTouched;

    std::unordered_set<const eTile*> mFireTiles;

    static int sDrawCount;
};

#endif // EPARTICLESYSTEM_H
