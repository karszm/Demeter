#ifndef EWEATHER_H
#define EWEATHER_H

#include <vector>
#include <random>

#include <SDL2/SDL.h>

class eDate;
class ePainter;

// Purely visual weather drawn as a screen layer over the map (below UI).
//
// The game has no weather state, so the weather is derived from the game
// date: every 10 day window of a month gets a deterministic roll (rain is
// more likely in winter; in December-February part of it falls as snow).
// Nothing is saved and loading a save gives the same weather.
// Snow melts immediately: flakes fade out where they land, the map never
// turns white. Intensity changes in real time, so the weather doesn't
// flicker at high game speeds.
//
// EZEUS_WEATHER=rain|snow|off forces the weather (testing).
class eWeather {
public:
    eWeather();

    enum class eType { none, rain, snow };

    struct eFrameParams {
        const eDate* fDate = nullptr;  // nullptr: no weather
        double fDtMs = 0.;
        int fDensity = 1;              // 0 low, 1 normal, 2 high
        int fViewW = 0;                // map area, logical pixels
        int fViewH = 0;
        int fCamX = 0;                 // camera (mDX, mDY without shake)
        int fCamY = 0;
    };

    void clear();
    void update(const eFrameParams& p);
    // Draws over the map area; originX/Y: screen position of the map area.
    void draw(const ePainter& p, const int originX, const int originY);

    eType type() const { return mType; }
    double intensity() const { return mIntensity; }
private:
    struct eDrop {
        float fX, fY;
        float fVX, fVY;
        float fGroundY;
        float fSize;       // streak length or flake diameter
        float fAlpha;
        float fPhase;
        float fMelt;       // snow: < 0 falling, otherwise seconds melting
        float fAge;
    };

    double rnd(const double a, const double b);
    void resetDrop(eDrop& d, const bool anywhere);
    static void target(const eDate& date, eType& type, double& intensity);

    std::minstd_rand mRng;

    eType mType = eType::none;
    double mIntensity = 0.;
    double mWindX = 80.;

    int mViewW = 0;
    int mViewH = 0;
    bool mHasCam = false;
    int mCamX = 0;
    int mCamY = 0;
    double mScale = 1.;
    int mWanted = 0;

    std::vector<eDrop> mDrops;
};

#endif // EWEATHER_H
