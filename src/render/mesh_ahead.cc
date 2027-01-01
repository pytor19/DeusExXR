// PERF:pose-helpers light-helpers
// Works out the poses of moving and animated models on helper cores. The drawing itself still goes through the
// models one by one on the drawing thread; it then finds each pose already done, exactly as if the model had not
// changed, and only lights it and hands over the triangles.
//
// The arithmetic here repeats what SceneRenderer::drawMesh and drawMeshWith do for a model whose place or pose
// changed, and has to follow them when they change. With [DeusExXR.Speed] ModelHelpers=0 in DeusEx.ini none of
// this runs and the drawing thread does the work itself.

#include "core/config.h"
#include "core/objects.h"
#include "engine/actor.h"
#include "engine/world.h"
#include "engine/props_engine.h"
#include "render/gl_math.h"
#include "render/scene_renderer.h"
#include "render/screen_clip.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>

namespace dx {
    namespace {
        bool same(const Vector& a, const Vector& b)
        {
            return a.x == b.x && a.y == b.y && a.z == b.z;
        }

        int helpersWanted()
        {
            static const int count = std::clamp(std::atoi(config::system().get("DeusExXR.Speed", "ModelHelpers").value_or("2").c_str()), 0, 3);
            return count;
        }

        // [DeusExXR.Speed] LightHelpers=1 also lets the helpers work out the light on the corners. Off unless asked
        // for: on the Quest it gained nothing (7.87 ms against 7.85 ms at the harbour, once 8.49 ms).
        bool lightHelp()
        {
            static const bool on = config::system().get("DeusExXR.Speed", "LightHelpers").value_or("0") == "1";
            return on;
        }

        void sphereAround(const std::vector<Vector>& points, Vector& center, float& radius)
        {
            if (points.empty()) {
                center = {};
                radius = 0;
                return;
            }
            Vector low = points[0];
            Vector high = points[0];
            for (const Vector& point : points) {
                low = { std::min(low.x, point.x), std::min(low.y, point.y), std::min(low.z, point.z) };
                high = { std::max(high.x, point.x), std::max(high.y, point.y), std::max(high.z, point.z) };
            }
            center = (low + high) * 0.5f;
            float radiusSquared = 0;
            for (const Vector& point : points) {
                radiusSquared = std::max(radiusSquared, (point - center).sizeSquared());
            }
            radius = std::sqrt(radiusSquared) + 1.0f;
        }
    }

    struct SceneRenderer::ShapeJob {
        UObject* actor = nullptr;
        bool light = false;
        UMesh* mesh = nullptr;
        ULodMesh* lodMesh = nullptr;
        MeshDrawCache* cache = nullptr;
        MeshPoseCaches* poses = nullptr;
        const std::vector<MeshTriangle>* triangles = nullptr;
        MeshTransform transform;
        MeshAnimState anim;
        bool doLod = false;
        bool doMorph = false;
        float targetSubset = -1;
        int32_t vertexSubset = 0;
        int32_t nonMorph = 0;
    };

    void SceneRenderer::shapeAhead(const std::vector<UObject*>& candidates, const View& view)
    {
        if (helpersWanted() <= 0) {
            return;
        }
        static std::vector<ShapeJob> jobs;
        jobs.clear();
        for (UObject* actor : candidates) {
            if (actor::DrawType(actor) != DT_Mesh || actor->isA(Name("Decal"))) {
                continue;
            }
            UObject* meshObject = actor::Mesh(actor);
            if (!meshObject) {
                continue;
            }
            objects::ensureLoaded(meshObject);
            UMesh* mesh = cast<UMesh>(meshObject);
            if (!mesh || mesh->frameVerts <= 0) {
                continue;
            }
            UObject* animSource = actor;
            UObject* owner = actor::Owner(actor);
            if (actor::bAnimByOwner(actor) && owner && owner->data) {
                animSource = owner;
            }
            ShapeJob job;
            job.mesh = mesh;
            Coords rotation = rotationAxes(actor::Rotation(actor));
            float drawScale = actor::DrawScale(actor);
            job.transform.origin = actor::Location(actor) + actor::PrePivot(actor);
            job.transform.x = rotation.xAxis * drawScale;
            job.transform.y = rotation.yAxis * (mirrorsMesh ? -drawScale : drawScale);
            job.transform.z = rotation.zAxis * drawScale;
            job.anim.sequence = actor::AnimSequence(animSource);
            job.anim.frame = actor::AnimFrame(animSource);
            for (int slot = 0; slot < 4; slot++) {
                job.anim.blendSequences[slot] = actor::BlendAnimSequence(animSource, slot);
                job.anim.blendFrames[slot] = actor::BlendAnimFrame(animSource, slot);
            }
            MeshDrawCache& cache = meshDrawCaches[{ actor, mesh, actor }];
            bool sameGeometry = cache.valid && same(cache.transform.origin, job.transform.origin) && same(cache.transform.x, job.transform.x) && same(cache.transform.y, job.transform.y) && same(cache.transform.z, job.transform.z) && cache.sequence == job.anim.sequence && cache.frame == job.anim.frame;
            for (int slot = 0; slot < 4 && sameGeometry; slot++) {
                sameGeometry = cache.blendSequences[slot] == job.anim.blendSequences[slot] && cache.blendFrames[slot] == job.anim.blendFrames[slot];
            }
            ULodMesh* lodMesh = cast<ULodMesh>(mesh);
            job.lodMesh = lodMesh;
            job.doLod = lodMesh && lodMesh->lodStrength != 0.0f && !lodMesh->collapsePointThus.empty();
            if (job.doLod) {
                int32_t modelVerts = static_cast<int32_t>(lodMesh->modelVerts);
                job.doMorph = lodMesh->lodMorph > 0.0f;
                float fovBias = static_cast<float>(std::tan(static_cast<double>(view.fov) * 0.008726646259971648));
                float meshVertLod = static_cast<float>(lodMesh->modelVerts) * 0.003f + 0.25f;
                float resFactor = meshDetail();
                float z = (actor::Location(actor) - view.location).dot(view.axes.xAxis);
                float dist = std::max(z - lodMesh->lodZDisplace, 1.0f);
                float den = 0.25f * lodMesh->lodStrength * dist * meshVertLod * fovBias;
                float num = lodMesh->meshScaleMax * actor::DrawScale(actor) * actor::LODBias(actor) * resFactor * 430.0f;
                float target = num / den * static_cast<float>(modelVerts);
                job.targetSubset = std::max(static_cast<float>(lodMesh->lodMinVerts), target);
                job.vertexSubset = std::min(static_cast<int32_t>(std::nearbyint(job.targetSubset)), modelVerts);
                if (job.doMorph) {
                    job.nonMorph = static_cast<int32_t>(std::nearbyint((1.0f - lodMesh->lodMorph) * job.targetSubset));
                    if (job.nonMorph >= job.vertexSubset) {
                        job.doMorph = false;
                    }
                }
                if (!job.doMorph && job.vertexSubset >= modelVerts) {
                    job.targetSubset = -1;
                }
            }
            if (sameGeometry && sameDetail(cache.lodTarget, job.targetSubset, eyeView != nullptr)) {
                continue;
            }
            job.cache = &cache;
            job.poses = &poseCaches[{ animSource, mesh }];
            job.triangles = &meshTriangles(mesh);
            // Two models that take their pose from the same owner would share one record: leave those alone.
            const bool shared = std::any_of(jobs.begin(), jobs.end(), [&job](const ShapeJob& other) {
                return other.poses == job.poses || other.cache == job.cache;
            });
            if (!shared) {
                job.actor = actor;
                job.light = lightHelp() && chooseLightsAhead(cache.kept, actor, view.location);
                jobs.push_back(job);
            }
        }
        if (jobs.size() < 2) {
            return;
        }
        const size_t helpers = std::min<size_t>(static_cast<size_t>(helpersWanted()), jobs.size() - 1);
        while (shapeCrew.size() < helpers) {
            shapeCrew.push_back(std::make_unique<SideWorker>());
        }
        if (shapeScratch.size() < helpers + 1) {
            shapeScratch.resize(helpers + 1);
        }
        std::atomic<size_t> next { 0 };
        const auto work = [this, &next](size_t seat) {
            for (size_t i = next.fetch_add(1); i < jobs.size(); i = next.fetch_add(1)) {
                shape(jobs[i], shapeScratch[seat]);
            }
        };
        for (size_t i = 0; i < helpers; i++) {
            shapeCrew[i]->start([&work, i] { work(i + 1); });
        }
        work(0);
        for (size_t i = 0; i < helpers; i++) {
            shapeCrew[i]->wait();
        }
    }

    // One model's pose, detail, surface directions and place in the world, into its record.
    void SceneRenderer::shape(ShapeJob& job, ShapeScratch& scratch)
    {
        UMesh* mesh = job.mesh;
        ULodMesh* lodMesh = job.lodMesh;
        MeshDrawCache& cache = *job.cache;
        const MeshTransform& transform = job.transform;
        bool doLod = job.doLod;
        bool doMorph = job.doMorph;
        int32_t vertexSubset = job.vertexSubset;
        const int32_t nonMorph = job.nonMorph;
        const float targetSubset = job.targetSubset;
        const std::vector<MeshTriangle>* triangleSource = job.triangles;
        std::vector<Vector>& pose = scratch.pose;
        std::vector<Vector>& normals = scratch.normals;
        std::vector<Vector>& world = scratch.world;
        std::vector<Vector>& worldNormals = scratch.worldNormals;
        std::vector<MeshTriangle>& lodTriangles = scratch.lodTriangles;
        std::vector<float>& lodAlphas = scratch.lodAlphas;

        int32_t requested = lodMesh && doLod ? vertexSubset + static_cast<int32_t>(lodMesh->specialVerts) : mesh->frameVerts;
        int32_t returned = mesh->animatedPose(job.anim, *job.poses, pose, requested);
        if (lodMesh && doLod) {
            vertexSubset = std::max(returned - static_cast<int32_t>(lodMesh->specialVerts), 0);
            if (doMorph && nonMorph >= vertexSubset) {
                doMorph = false;
            }
            if (!doMorph && vertexSubset >= static_cast<int32_t>(lodMesh->modelVerts)) {
                doLod = false;
            }
        }
        if (doLod) {
            lodAlphas.assign(lodMesh->modelVerts, 0.0f);
            if (doMorph) {
                float inverse = 1.0f / (targetSubset * lodMesh->lodMorph);
                for (int32_t i = vertexSubset - 1; i > nonMorph; i--) {
                    float alpha = std::min(1.0f, static_cast<float>(i - nonMorph) * inverse);
                    int32_t target = static_cast<size_t>(i) < lodMesh->collapsePointThus.size() ? lodMesh->collapsePointThus[static_cast<size_t>(i)] : 0;
                    size_t from = static_cast<size_t>(lodMesh->poseVertex(i));
                    size_t to = static_cast<size_t>(lodMesh->poseVertex(target));
                    if (target > 0 && from < pose.size() && to < pose.size()) {
                        pose[from] += (pose[to] - pose[from]) * alpha;
                    } else {
                        alpha = 0.0f;
                    }
                    lodAlphas[static_cast<size_t>(i)] = alpha;
                }
            }
            lodMesh->lodTriangles(vertexSubset, doMorph, nonMorph, lodAlphas, lodTriangles);
            triangleSource = &lodTriangles;
        }
        normals.assign(pose.size(), Vector {});
        for (const MeshTriangle& triangle : *triangleSource) {
            if (static_cast<size_t>(triangle.vertex[0]) >= pose.size() || static_cast<size_t>(triangle.vertex[1]) >= pose.size() || static_cast<size_t>(triangle.vertex[2]) >= pose.size()) {
                continue;
            }
            const Vector& a = pose[static_cast<size_t>(triangle.vertex[0])];
            const Vector& b = pose[static_cast<size_t>(triangle.vertex[1])];
            const Vector& c = pose[static_cast<size_t>(triangle.vertex[2])];
            Vector normal = (b - a).cross(c - a);
            normal = normal * (1.0f / std::sqrt(normal.sizeSquared() + 0.001f));
            for (int i = 0; i < 3; i++) {
                normals[static_cast<size_t>(triangle.vertex[i])] += normal;
            }
        }
        world.resize(pose.size());
        worldNormals.resize(pose.size());
        for (size_t i = 0; i < pose.size(); i++) {
            world[i] = transform.origin + transform.x * pose[i].x + transform.y * pose[i].y + transform.z * pose[i].z;
            worldNormals[i] = (transform.x * normals[i].x + transform.y * normals[i].y + transform.z * normals[i].z).normal();
        }

        sphereAround(world, cache.sphereCenter, cache.sphereRadius);
        cache.valid = true;
        cache.transform = transform;
        cache.sequence = job.anim.sequence;
        cache.frame = job.anim.frame;
        for (int slot = 0; slot < 4; slot++) {
            cache.blendSequences[slot] = job.anim.blendSequences[slot];
            cache.blendFrames[slot] = job.anim.blendFrames[slot];
        }
        cache.lodTarget = targetSubset;
        // The triangles kept from before belong to the old shape.
        cache.cacheable = false;
        cache.world.swap(world);
        cache.worldNormals.swap(worldNormals);
        cache.lodTriangles = triangleSource == &lodTriangles;
        if (cache.lodTriangles) {
            cache.triangles.swap(lodTriangles);
        }
        if (job.light) {
            lightCornersAhead(cache.kept, job.actor, cache.world, cache.worldNormals, cache.lodTriangles ? cache.triangles : *job.triangles);
        }
    }
}
