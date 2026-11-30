#include "eparticleemitters.h"

#include <algorithm>

#include "buildings/ebuilding.h"
#include "buildings/eemployingbuilding.h"
#include "buildings/eprocessingbuilding.h"
#include "buildings/eresourcecollectbuilding.h"

namespace {
    using K = eParticleKind;

    // metal work: chimney smoke and sparks from the forge
    const eEmitterDef sFoundry[] = {
        {K::smoke, 0.42f, 0.10f, 5.f},
        {K::sparks, 0.55f, 0.50f, 5.f},
    };
    const eEmitterDef sMint[] = {
        {K::smoke, 0.45f, 0.12f, 4.f},
        {K::sparks, 0.55f, 0.55f, 3.f},
    };
    const eEmitterDef sRefinery[] = {
        {K::smoke, 0.45f, 0.10f, 5.f},
        {K::sparks, 0.50f, 0.50f, 3.f},
    };
    const eEmitterDef sArmory[] = {
        {K::smoke, 0.40f, 0.12f, 4.f},
        {K::sparks, 0.55f, 0.55f, 6.f},
    };
    const eEmitterDef sSculptureStudio[] = {
        {K::smoke, 0.45f, 0.15f, 3.f},
        {K::sparks, 0.55f, 0.55f, 2.f},
    };
    const eEmitterDef sChariotFactory[] = {
        {K::smoke, 0.45f, 0.15f, 3.f},
    };
    const eEmitterDef sTriremeWharf[] = {
        {K::smoke, 0.50f, 0.20f, 2.5f},
    };
    // stone and wood dust
    const eEmitterDef sTimberMill[] = {
        {K::dust, 0.50f, 0.70f, 3.f},
    };
    const eEmitterDef sMasonryShop[] = {
        {K::dust, 0.50f, 0.70f, 3.f},
    };
    const eEmitterDef sBlackMarbleWorkshop[] = {
        {K::dust, 0.50f, 0.70f, 3.f},
    };
    // steam
    const eEmitterDef sOlivePress[] = {
        {K::steam, 0.48f, 0.25f, 3.f},
    };
    const eEmitterDef sWinery[] = {
        {K::steam, 0.48f, 0.25f, 3.f},
    };
    const eEmitterDef sDairy[] = {
        {K::steam, 0.48f, 0.30f, 2.5f},
    };

    template <int N>
    const eEmitterDef* ret(const eEmitterDef (&a)[N], int& n) {
        n = N;
        return a;
    }
}

const eEmitterDef* eParticleEmitters::emitters(const eBuildingType type,
                                               int& n) {
    switch(type) {
    case eBuildingType::foundry: return ret(sFoundry, n);
    case eBuildingType::mint: return ret(sMint, n);
    case eBuildingType::refinery: return ret(sRefinery, n);
    case eBuildingType::armory: return ret(sArmory, n);
    case eBuildingType::sculptureStudio: return ret(sSculptureStudio, n);
    case eBuildingType::chariotFactory: return ret(sChariotFactory, n);
    case eBuildingType::triremeWharf: return ret(sTriremeWharf, n);
    case eBuildingType::timberMill: return ret(sTimberMill, n);
    case eBuildingType::masonryShop: return ret(sMasonryShop, n);
    case eBuildingType::blackMarbleWorkshop:
        return ret(sBlackMarbleWorkshop, n);
    case eBuildingType::olivePress: return ret(sOlivePress, n);
    case eBuildingType::winery: return ret(sWinery, n);
    case eBuildingType::dairy: return ret(sDairy, n);
    default: break;
    }
    n = 0;
    return nullptr;
}

double eParticleEmitters::workIntensity(eBuilding* const b) {
    // the same gate that animates the original building overlays
    if(!b->overlayEnabled()) return 0.;
    double intensity = 1.;
    if(const auto e = dynamic_cast<const eEmployingBuilding*>(b)) {
        if(e->shutDown()) return 0.;
        intensity = std::min(1.5, e->effectiveness());
        if(intensity <= 0.) return 0.;
    }
    if(const auto p = dynamic_cast<const eProcessingBuilding*>(b)) {
        if(p->rawCount() <= 0) return 0.;
    } else if(const auto c = dynamic_cast<const eResourceCollectBuilding*>(b)) {
        // waiting for raw material (e.g. ore not delivered yet)
        if(c->rawCount() <= 0) return 0.;
    }
    return intensity;
}
