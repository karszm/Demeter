#ifndef EPARTICLEEMITTERS_H
#define EPARTICLEEMITTERS_H

#include "eparticlesystem.h"

class eBuilding;
enum class eBuildingType;

// Which buildings emit particles while they work, and from where.
//
// Emission points are fractions of the building's main sprite rect
// (0, 0 = top left, 1, 1 = bottom right). Building sprites don't rotate with
// the map, so a fraction of the sprite is the same spot (e.g. a chimney) in
// every direction and at every tile size.
//
// Houses are intentionally absent: they only smoke when on fire or after
// they collapse (handled by eParticleSystem::emitFire / collapse).
struct eEmitterDef {
    eParticleKind fKind;
    float fX;       // fraction of sprite width
    float fY;       // fraction of sprite height
    float fRate;    // particles per second at full effectiveness
};

namespace eParticleEmitters {
    // Emitters of the building type; n = 0 when it has none.
    const eEmitterDef* emitters(const eBuildingType type, int& n);
    // 0 when the building is not working, otherwise [0, 1.5]: employment
    // effectiveness (blessed/cursed included). Reads state only.
    double workIntensity(eBuilding* const b);
}

#endif // EPARTICLEEMITTERS_H
