#pragma once

// PERF:pose-helpers

#include "engine/mesh.h"
#include "engine/resources.h"

#include <cstdint>
#include <vector>

// Working out the poses of the models that moved, on helper cores, before the models are drawn one by one.
namespace dx {
    // Lists that one thread fills again and again, so that it does not ask for memory in every frame.
    struct ShapeScratch {
        std::vector<Vector> pose;
        std::vector<Vector> normals;
        std::vector<Vector> world;
        std::vector<Vector> worldNormals;
        std::vector<MeshTriangle> lodTriangles;
        std::vector<float> lodAlphas;
    };
}
