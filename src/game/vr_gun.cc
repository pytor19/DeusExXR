#include "game/vr_gun.h"
#include "game/vr_names.h"

#include "core/objects.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace game::vrgun {
    namespace {
        struct Gun {
            const char* mesh;
            // Pairs of corners of the model. The place is the middle between them, so that it moves with the animation.
            std::array<int32_t, 2> muzzle;
            // Two places on a line along the barrel.
            std::array<int32_t, 2> rear;
            std::array<int32_t, 2> front;
            // From the rear place: along the barrel and up.
            float scopeAlong;
            float scopeUp;
            float scopeScale;
            float silencerScale;
        };

        constexpr std::array<Gun, 6> Guns { {
            { "Glock", { 93, 76 }, { 147, 133 }, { 118, 121 }, 6.5f, -0.8f, 1.0f, 0 },
            { "StealthPistol", { 18, 55 }, { 122, 132 }, { 12, 135 }, 5.0f, 0.0f, 0.9f, 0 },
            { "AssaultGun", { 227, 240 }, { 93, 92 }, { 71, 216 }, 0, 0, 0, 1.0f },
            { "SniperRifle", { 123, 148 }, { 20, 149 }, { 29, 0 }, 0, 0, 0, 2.1f },
            { "PlasmaRifle", { 63, 152 }, { 29, 22 }, { 63, 66 }, -9.0f, -0.7f, 1.4f, 0 },
            { "MiniCrossbow", { 118, 101 }, { 105, 104 }, { 118, 101 }, 9.0f, 1.0f, 0.8f, 0 },
        } };

        dx::Vector between(const std::vector<dx::Vector>& pose, const std::array<int32_t, 2>& corners)
        {
            return (pose[static_cast<size_t>(corners[0])] + pose[static_cast<size_t>(corners[1])]) * 0.5f;
        }

        enum class Paint : uint8_t {
            Metal,
            Edge,
            Red,
            Glass,
        };

        dx::UTexture* paint()
        {
            static dx::UTexture* texture = nullptr;
            if (texture) {
                return texture;
            }
            constexpr uint32_t size = 64;
            constexpr std::array<std::array<int, 3>, 4> colors { { { 50, 52, 56 }, { 88, 90, 94 }, { 190, 24, 18 }, { 46, 74, 112 } } };
            texture = dx::cast<dx::UTexture>(dx::objects::newObject(game::vrnames::cls("Engine.Texture"), dx::objects::packageObject(dx::Name("Transient")), dx::Name("VrGunPaint"), dx::RF_Public));
            // Four bytes for each dot: blue, green, red and alpha.
            *texture->propertyAddress(dx::Name("Format")) = 5;
            dx::TextureMip mip;
            mip.width = size;
            mip.height = size;
            mip.data.resize(static_cast<size_t>(size) * size * 4);
            for (uint32_t y = 0; y < size; y++) {
                for (uint32_t x = 0; x < size; x++) {
                    const auto& color = colors[x / (size / 4)];
                    // A little unevenness, like the game's own gun textures.
                    const int grain = static_cast<int>((x * 7349u + y * 9151u + x * y * 31u) % 11u) - 5;
                    uint8_t* dot = &mip.data[(static_cast<size_t>(y) * size + x) * 4];
                    for (size_t i = 0; i < 3; i++) {
                        dot[i] = static_cast<uint8_t>(std::clamp(color[2 - i] + grain, 0, 255));
                    }
                    dot[3] = 255;
                }
            }
            texture->mips.push_back(std::move(mip));
            return texture;
        }

        class Builder {
        public:
            uint16_t corner(const dx::Vector& place)
            {
                verts.push_back(place);
                return static_cast<uint16_t>(verts.size() - 1);
            }

            // Turns the triangle so that its front faces away from the given point.
            void triangle(uint16_t a, uint16_t b, uint16_t c, Paint color, const dx::Vector& inside)
            {
                const dx::Vector middle = (verts[a] + verts[b] + verts[c]) / 3.0f;
                if ((verts[b] - verts[a]).cross(verts[c] - verts[a]).dot(middle - inside) < 0) {
                    std::swap(b, c);
                }
                dx::MeshTri tri;
                const std::array<uint16_t, 3> corners { a, b, c };
                for (size_t i = 0; i < 3; i++) {
                    tri.vertex[i] = corners[i];
                    const int left = static_cast<int>(color) * 64;
                    tri.uv[i][0] = static_cast<uint8_t>(left + 16 + (i == 1 ? 32 : 0));
                    tri.uv[i][1] = static_cast<uint8_t>(60 + (i == 2 ? 120 : 0));
                }
                tris.push_back(tri);
            }

            // Part of a round tube along x.
            void tube(float x0, float r0, float x1, float r1, float z, Paint color)
            {
                constexpr int sides = 14;
                std::array<uint16_t, sides> back {};
                std::array<uint16_t, sides> front {};
                for (int i = 0; i < sides; i++) {
                    const dx::Vector out = around(i, sides);
                    back[static_cast<size_t>(i)] = corner(dx::Vector { x0, 0, z } + out * r0);
                    front[static_cast<size_t>(i)] = corner(dx::Vector { x1, 0, z } + out * r1);
                }
                const dx::Vector inside { (x0 + x1) / 2, 0, z };
                for (size_t i = 0; i < sides; i++) {
                    const size_t next = (i + 1) % sides;
                    triangle(back[i], front[i], front[next], color, inside);
                    triangle(back[i], front[next], back[next], color, inside);
                }
            }

            // A flat ring, or a disc when the inner radius is zero.
            void ring(float x, float inner, float outer, float z, bool forward, Paint color)
            {
                constexpr int sides = 14;
                const dx::Vector inside { forward ? x - 1 : x + 1, 0, z };
                std::array<uint16_t, sides> edge {};
                std::array<uint16_t, sides> hole {};
                for (int i = 0; i < sides; i++) {
                    const dx::Vector out = around(i, sides);
                    edge[static_cast<size_t>(i)] = corner(dx::Vector { x, 0, z } + out * outer);
                    hole[static_cast<size_t>(i)] = corner(dx::Vector { x, 0, z } + out * inner);
                }
                for (size_t i = 0; i < sides; i++) {
                    const size_t next = (i + 1) % sides;
                    triangle(edge[i], edge[next], hole[i], color, inside);
                    if (inner > 0) {
                        triangle(edge[next], hole[next], hole[i], color, inside);
                    }
                }
            }

            void box(const dx::Vector& low, const dx::Vector& high, Paint color)
            {
                const dx::Vector inside = (low + high) * 0.5f;
                for (int axis = 0; axis < 3; axis++) {
                    for (const float side : { 0.0f, 1.0f }) {
                        std::array<uint16_t, 4> corners {};
                        for (int i = 0; i < 4; i++) {
                            std::array<float, 3> part {};
                            part[static_cast<size_t>(axis)] = side;
                            part[static_cast<size_t>((axis + 1) % 3)] = i == 1 || i == 2 ? 1.0f : 0.0f;
                            part[static_cast<size_t>((axis + 2) % 3)] = i >= 2 ? 1.0f : 0.0f;
                            corners[static_cast<size_t>(i)] = corner(low + (high - low) * dx::Vector { part[0], part[1], part[2] });
                        }
                        triangle(corners[0], corners[1], corners[2], color, inside);
                        triangle(corners[0], corners[2], corners[3], color, inside);
                    }
                }
            }

            dx::UMesh* build(const char* name)
            {
                auto* mesh = dx::cast<dx::UMesh>(dx::objects::newObject(dx::objects::intrinsicClass(dx::Name("Mesh")), dx::objects::packageObject(dx::Name("Transient")), dx::Name(name), dx::RF_Public));
                mesh->frameVerts = static_cast<int32_t>(verts.size());
                mesh->animFrames = 1;
                mesh->scale = { 1, 1, 1 };
                mesh->verts = std::move(verts);
                mesh->tris = std::move(tris);
                mesh->textures = { paint() };
                mesh->textureLod = { 0.0f };
                return mesh;
            }

        private:
            static dx::Vector around(int i, int sides)
            {
                const float angle = 2.0f * dx::Pi * static_cast<float>(i) / static_cast<float>(sides);
                return { 0, std::cos(angle), std::sin(angle) };
            }

            std::vector<dx::Vector> verts;
            std::vector<dx::MeshTri> tris;
        };
    }

    GunPlaces findPlaces(const dx::UMesh* mesh, const std::vector<dx::Vector>& pose)
    {
        GunPlaces places;
        places.axes = { {}, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        if (!mesh || pose.empty()) {
            return places;
        }
        const auto gun = std::find_if(Guns.begin(), Guns.end(), [&](const Gun& g) { return mesh->name == dx::Name(g.mesh); });
        if (gun == Guns.end() || pose.size() < 160) {
            // The fingers reach farther than a multitool, so its own top corners are used.
            if (mesh->name == dx::Name("MultitoolPOV")) {
                float top = -1000;
                int found = 0;
                for (const bool measure : { true, false }) {
                    for (const dx::MeshTriangle& triangle : mesh->triangles()) {
                        for (const auto vertex : triangle.vertex) {
                            if (triangle.textureIndex != 0 || static_cast<size_t>(vertex) >= pose.size()) {
                                continue;
                            }
                            const dx::Vector& corner = pose[static_cast<size_t>(vertex)];
                            if (measure) {
                                top = std::max(top, corner.z);
                            } else if (corner.z > top - 0.5f) {
                                places.muzzle += corner;
                                found++;
                            }
                        }
                    }
                }
                if (found > 0) {
                    places.muzzle = places.muzzle / static_cast<float>(found);
                    places.port = places.muzzle;
                    return places;
                }
            }
            // Other items: the part that is farthest ahead, and half way back from it.
            float ahead = pose.front().x;
            for (const dx::Vector& corner : pose) {
                ahead = std::max(ahead, corner.x);
            }
            int count = 0;
            for (const dx::Vector& corner : pose) {
                if (corner.x > ahead - 1.0f) {
                    places.muzzle += corner;
                    count++;
                }
            }
            places.muzzle = places.muzzle / static_cast<float>(count);
            places.port = places.muzzle - dx::Vector { 14, 0, 0 };
            return places;
        }
        const dx::Vector rear = between(pose, gun->rear);
        const dx::Vector front = between(pose, gun->front);
        const dx::Vector along = (front - rear).normal();
        const dx::Vector right = dx::Vector { 0, 0, 1 }.cross(along).normal();
        const dx::Vector up = along.cross(right);
        places.axes = { {}, along, right, up };
        places.muzzle = between(pose, gun->muzzle);
        places.port = (rear + front) * 0.5f;
        places.scope = rear + along * gun->scopeAlong + up * gun->scopeUp;
        places.scopeScale = gun->scopeScale;
        places.silencerScale = gun->silencerScale;
        return places;
    }

    namespace {
        struct ArmModel {
            const char* mesh;
            int32_t corners;
            // One corner of each separate piece of the left arm.
            std::array<int32_t, 2> pieces;
            // The same three places on the left and on the right sleeve.
            std::array<size_t, 3> left;
            std::array<size_t, 3> right;
        };

        constexpr std::array<ArmModel, 1> ArmModels { {
            { "HDTPWeaponPistol", 1493, { 4, 13 }, { 73, 6, 72 }, { 9, 327, 341 } },
        } };

        // Which corners belong to the left arm.
        std::vector<bool> armCorners(const dx::ULodMesh& mesh, const ArmModel& model)
        {
            std::vector<bool> arm(static_cast<size_t>(mesh.frameVerts));
            for (const int32_t corner : model.pieces) {
                arm[static_cast<size_t>(corner)] = true;
            }
            const std::vector<dx::MeshTriangle> triangles = mesh.triangles();
            for (bool grown = true; grown;) {
                grown = false;
                for (const dx::MeshTriangle& triangle : triangles) {
                    const int found = static_cast<int>(std::count_if(std::begin(triangle.vertex), std::end(triangle.vertex), [&](int32_t v) { return arm[static_cast<size_t>(v)]; }));
                    if (found == 1 || found == 2) {
                        grown = true;
                        for (const int32_t v : triangle.vertex) {
                            arm[static_cast<size_t>(v)] = true;
                        }
                    }
                }
            }
            return arm;
        }

        // A copy that shows only the arm, or only the rest.
        dx::UMesh* part(const dx::ULodMesh& mesh, const std::vector<bool>& arm, bool keepsArm, const char* name)
        {
            auto* copy = dx::cast<dx::ULodMesh>(dx::objects::newObject(dx::objects::intrinsicClass(dx::Name("LodMesh")), dx::objects::packageObject(dx::Name("Transient")), dx::Name(name), dx::RF_Public));
            if (!copy) {
                return nullptr;
            }
            copy->bounds = mesh.bounds;
            copy->sphere = mesh.sphere;
            copy->verts = mesh.verts;
            copy->tris = mesh.tris;
            copy->sequences = mesh.sequences;
            copy->meshBounds = mesh.meshBounds;
            copy->meshSphere = mesh.meshSphere;
            copy->connects = mesh.connects;
            copy->vertLinks = mesh.vertLinks;
            copy->frameBounds = mesh.frameBounds;
            copy->frameSpheres = mesh.frameSpheres;
            copy->frameVerts = mesh.frameVerts;
            copy->animFrames = mesh.animFrames;
            copy->andFlags = mesh.andFlags;
            copy->orFlags = mesh.orFlags;
            copy->scale = mesh.scale;
            copy->origin = mesh.origin;
            copy->rotOrigin = mesh.rotOrigin;
            copy->textureLod = mesh.textureLod;
            copy->collapsePointThus = mesh.collapsePointThus;
            copy->faceLevel = mesh.faceLevel;
            copy->faces = mesh.faces;
            copy->collapseWedgeThus = mesh.collapseWedgeThus;
            copy->wedges = mesh.wedges;
            copy->materials = mesh.materials;
            copy->specialFaces = mesh.specialFaces;
            copy->modelVerts = mesh.modelVerts;
            copy->specialVerts = mesh.specialVerts;
            copy->meshScaleMax = mesh.meshScaleMax;
            copy->lodHysteresis = mesh.lodHysteresis;
            copy->lodStrength = mesh.lodStrength;
            copy->lodMinVerts = mesh.lodMinVerts;
            copy->lodMorph = mesh.lodMorph;
            copy->lodZDisplace = mesh.lodZDisplace;
            copy->remapAnimVerts = mesh.remapAnimVerts;
            copy->oldFrameVerts = mesh.oldFrameVerts;
            // A triangle between one corner and itself cannot be seen.
            for (dx::MeshFace& face : copy->faces) {
                if (arm[static_cast<size_t>(mesh.poseVertex(mesh.wedges[face.wedge[0]].vertex))] != keepsArm) {
                    face.wedge[1] = face.wedge[0];
                    face.wedge[2] = face.wedge[0];
                }
            }
            return copy;
        }

        // Axes that turn with three places.
        dx::Coords axesOf(const std::array<dx::Vector, 3>& places)
        {
            dx::Coords axes;
            axes.xAxis = (places[1] - places[0]).normal();
            const dx::Vector side = places[2] - places[0];
            axes.yAxis = (side - axes.xAxis * side.dot(axes.xAxis)).normal();
            axes.zAxis = axes.xAxis.cross(axes.yAxis);
            return axes;
        }
    }

    const FreeHand* freeHand(const dx::UMesh* mesh, const dx::Vector& place, const dx::Coords& axes, float size)
    {
        static FreeHand result;
        static dx::Name made;
        static std::vector<bool> arm;
        const auto* whole = dx::cast<const dx::ULodMesh>(mesh);
        const auto model = std::find_if(ArmModels.begin(), ArmModels.end(), [&](const ArmModel& m) { return whole && whole->name == dx::Name(m.mesh) && whole->frameVerts == m.corners; });
        if (model == ArmModels.end()) {
            return nullptr;
        }
        if (made != whole->name) {
            made = whole->name;
            arm = armCorners(*whole, *model);
            result.gun = part(*whole, arm, false, "VrGunAlone");
            result.hand = part(*whole, arm, true, "VrFreeHand");
        }
        if (!result.gun || !result.hand) {
            return nullptr;
        }
        result.gun->textures = whole->textures;
        result.hand->textures = whole->textures;
        std::vector<dx::Vector> pose;
        whole->framePose(dx::Name("Still"), 0.0f, pose);
        std::array<dx::Vector, 3> from;
        std::array<dx::Vector, 3> to;
        for (size_t i = 0; i < 3; i++) {
            from[i] = pose[model->left[i]] * size;
            to[i] = place + dx::untransformVector(axes, pose[model->right[i]] * size);
            to[i].y = -to[i].y;
        }
        const dx::Coords old = axesOf(from);
        const dx::Coords now = axesOf(to);
        auto turn = [&](const dx::Vector& v) { return dx::untransformVector(now, dx::transformVector(old, v)); };
        // The open hand would show its palm to the face. Turned around the arm it looks inward, with the thumb up.
        auto placed = [&](size_t corner) { return to[0] + turn(pose[corner] * size - from[0]); };
        size_t ahead = static_cast<size_t>(model->left[0]);
        size_t behind = ahead;
        for (size_t i = 0; i < pose.size() && i < arm.size(); i++) {
            if (arm[i]) {
                ahead = placed(i).x > placed(ahead).x ? i : ahead;
                behind = placed(i).x < placed(behind).x ? i : behind;
            }
        }
        const dx::Vector fingers = placed(ahead);
        const dx::Vector along = (fingers - placed(behind)).normal();
        constexpr float roll = -80.0f * dx::Pi / 180.0f;
        auto rolled = [&](const dx::Vector& v) { return v * std::cos(roll) + along.cross(v) * std::sin(roll) + along * (along.dot(v) * (1.0f - std::cos(roll))); };
        result.axes = { {}, rolled(turn({ 1, 0, 0 })), rolled(turn({ 0, 1, 0 })), rolled(turn({ 0, 0, 1 })) };
        result.offset = fingers + rolled(to[0] - turn(from[0]) - fingers);
        return &result;
    }

    dx::UMesh* silencerMesh()
    {
        static dx::UMesh* mesh = nullptr;
        if (!mesh) {
            Builder part;
            part.tube(-1.0f, 0.95f, 0.2f, 0.95f, 0, Paint::Edge);
            part.ring(0.2f, 0.95f, 1.1f, 0, false, Paint::Edge);
            part.tube(0.2f, 1.1f, 6.6f, 1.1f, 0, Paint::Metal);
            part.tube(6.6f, 1.1f, 7.0f, 0.9f, 0, Paint::Edge);
            part.ring(7.0f, 0.4f, 0.9f, 0, true, Paint::Edge);
            part.ring(6.8f, 0, 0.5f, 0, true, Paint::Metal);
            mesh = part.build("VrSilencer");
        }
        return mesh;
    }

    dx::UMesh* laserMesh()
    {
        static dx::UMesh* mesh = nullptr;
        if (!mesh) {
            Builder part;
            part.box({ -3.2f, -0.5f, -0.5f }, { 0, 0.5f, 0.5f }, Paint::Metal);
            part.box({ -2.6f, -0.3f, 0.45f }, { -0.6f, 0.3f, 0.9f }, Paint::Edge);
            part.tube(-0.1f, 0.34f, 0.2f, 0.34f, 0, Paint::Edge);
            part.ring(0.2f, 0, 0.34f, 0, true, Paint::Red);
            mesh = part.build("VrLaser");
        }
        return mesh;
    }

    dx::UMesh* scopeMesh()
    {
        static dx::UMesh* mesh = nullptr;
        if (!mesh) {
            constexpr float z = 1.7f;
            Builder part;
            part.box({ -1.9f, -0.3f, -0.2f }, { -1.1f, 0.3f, z - 0.4f }, Paint::Edge);
            part.box({ 1.1f, -0.3f, -0.2f }, { 1.9f, 0.3f, z - 0.4f }, Paint::Edge);
            part.tube(-4.0f, 0.95f, -2.7f, 0.95f, z, Paint::Metal);
            part.tube(-2.7f, 0.95f, -2.2f, 0.65f, z, Paint::Metal);
            part.tube(-2.2f, 0.65f, 2.0f, 0.65f, z, Paint::Metal);
            part.tube(2.0f, 0.65f, 2.8f, 1.05f, z, Paint::Metal);
            part.tube(2.8f, 1.05f, 4.4f, 1.05f, z, Paint::Metal);
            part.tube(-0.4f, 0.8f, 0.4f, 0.8f, z, Paint::Edge);
            part.ring(-4.0f, 0.75f, 0.95f, z, false, Paint::Edge);
            part.ring(4.4f, 0.85f, 1.05f, z, true, Paint::Edge);
            part.ring(-3.9f, 0, 0.8f, z, false, Paint::Glass);
            part.ring(4.3f, 0, 0.9f, z, true, Paint::Glass);
            mesh = part.build("VrScope");
        }
        return mesh;
    }
}
