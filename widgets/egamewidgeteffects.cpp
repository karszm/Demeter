#include "egamewidget.h"

#include <algorithm>

#include "emainwindow.h"
#include "eframeclock.h"
#include "etilehelper.h"
#include "engine/egameboard.h"

// Purely visual effects (particles, weather). Nothing here changes the game
// state; with both settings off nothing is emitted or drawn.

void eGameWidget::clearEffects() {
    mParticles.clear();
    mWeather.clear();
    mPendingCollapses.clear();
}

void eGameWidget::beginEffectsFrame() {
    // the FPS overlay reads this frame's count after painting
    eParticleSystem::takeDrawCount();
    const auto& s = window()->settings();
    const bool particles = s.fParticles;
    const bool weather = s.fWeather && !mEditorMode;
    if(!particles && mParticlesOn) mParticles.clear();
    if(!weather && mWeatherOn) mWeather.clear();
    mParticlesOn = particles;
    mWeatherOn = weather;

    const double dtMs = eFrameClock::frameDtMs();

    if(mParticlesOn) {
        eParticleSystem::eFrameParams fp;
        fp.fDtMs = dtMs;
        fp.fDir = mBoard->direction();
        fp.fBoardW = mBoard->width();
        fp.fBoardH = mBoard->height();
        fp.fTileH = mTileH;
        fp.fDensity = s.fParticleDensity;
        // characters stand still while paused or a dialog is open
        fp.fSimRunning = !mPaused && !mLocked && !mMsgBox && !mInfoWidget;
        mParticles.beginFrame(fp);
        for(const auto& r : mPendingCollapses) {
            particlesCollapse(r);
        }
    }
    mPendingCollapses.clear();

    if(mWeatherOn) {
        eWeather::eFrameParams wp;
        wp.fDate = &mBoard->date();
        wp.fDtMs = dtMs;
        wp.fDensity = s.fParticleDensity;
        wp.fViewW = std::max(0, width() - mGm->width());
        wp.fViewH = height();
        wp.fCamX = mDX;
        wp.fCamY = mDY;
        mWeather.update(wp);
    }
}

void eGameWidget::particlesCollapse(const SDL_Rect& tileRect) {
    const int cx = tileRect.x + tileRect.w/2;
    const int cy = tileRect.y + tileRect.h/2;
    const auto ct = mBoard->tile(cx, cy);
    if(!ct || !tileVisible(ct)) return;
    const auto dir = mBoard->direction();
    const int boardw = mBoard->width();
    const int boardh = mBoard->height();
    const auto rr = eTileHelper::toRotatedRect(tileRect, dir, boardw, boardh);
    const int a = mDrawElevation ? ct->altitude() : 0;
    // the ground center of rotated tile (rtx, rty) is (rtx + 1.5, rty + 1.5)
    // in tile painter coordinates (see drawFire in egamewidgetpaint.cpp)
    const double x = rr.x + 0.5*rr.w + 1. - a;
    const double y = rr.y + 0.5*rr.h + 1. - a;
    double ux;
    double uy;
    eParticleSystem::tpToUnits(x, y, ux, uy);
    const int span = std::max(tileRect.w, tileRect.h);
    // anchored at the building's front tile, drawn after everything behind
    mParticles.collapse(ux, uy, span, rr.x + rr.w - 1, rr.y + rr.h - 1);
}

void eGameWidget::drawWeather(ePainter& p) {
    if(!mWeatherOn) return;
    // the painter is translated by the camera; the weather is a screen layer
    mWeather.draw(p, p.x() - mDX, p.y() - mDY);
}
