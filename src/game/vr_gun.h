#pragma once

#include "core/math.h"
#include "engine/mesh.h"

#include <vector>

// Where things are on a held gun, and the parts that weapon mods add to it.
namespace game::vrgun {
    struct GunPlaces {
        // All in the model's own space.
        dx::Vector muzzle;
        // Where empty cases come out.
        dx::Vector port;
        // Along the barrel, to its right and up.
        dx::Coords axes;
        // Under the middle of a scope.
        dx::Vector scope;
        // Zero where the gun cannot have the part, or already has one in its model.
        float silencerScale = 0;
        float scopeScale = 0;
    };

    GunPlaces findPlaces(const dx::UMesh* mesh, const std::vector<dx::Vector>& pose);

    // Some mods have a pistol with a left arm in its model, which a flat screen only shows while loading. Otherwise it
    // waits below the gun. This is such a model in two parts.
    struct FreeHand {
        dx::UMesh* gun = nullptr;
        dx::UMesh* hand = nullptr;
        // Places the arm the way the right one is held, but as its mirror image. Turns the axes of the model, then moves it.
        dx::Coords axes;
        dx::Vector offset;
    };

    // Null for a model without one. The place and axes of the gun are as seen from the controller that holds it.
    const FreeHand* freeHand(const dx::UMesh* mesh, const dx::Vector& place, const dx::Coords& axes, float size);

    // The game has no models of its own for these. They point along x, and are as big as they would be on a pistol.
    // The silencer starts at the muzzle, the laser ends where its beam starts, and the scope stands on its mount.
    dx::UMesh* silencerMesh();
    dx::UMesh* laserMesh();
    dx::UMesh* scopeMesh();
}
