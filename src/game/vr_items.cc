#include "game/vr_play.h"

#include "engine/actor_selection.h"

namespace game {
    // The game places a held item relative to its own aim. Here it moves to the hand instead.
    void VrPlay::drawVrHeldActor(dx::UObject* actor, const dx::EyeView& eye)
    {
        if (!actor || actor->destroyed || !actor->data) {
            return;
        }
        dx::UObject* player = vrPlayer();
        const dx::Vector location = dx::actor::Location(actor);
        const dx::Rotator rotation = dx::actor::Rotation(actor);
        const float size = dx::actor::DrawScale(actor);
        // Weapons and tools are drawn with a hand and follow the controller. Everything else, such as a
        // medkit or the gas mask, stays in the middle and low, in front of the chest.
        dx::UClass* pickup = dx::objects::findClass("DeusEx.DeusExPickup");
        dx::UClass* tool = dx::objects::findClass("DeusEx.SkilledTool");
        vrMirrorsItem = false;
        const game::vrgun::FreeHand* free = nullptr;
        if (player && vrOwnsView(player) && pickup && tool && actor->cls->isChildOf(pickup) && !actor->cls->isChildOf(tool)) {
            if (vrScopeView(player)) {
                return;
            }
            const dx::Vector& side = vrHeadCamera.axes.yAxis;
            const dx::Coords front = dx::rotationAxes({ 0, dx::vectorRotation({ side.y, -side.x, 0 }).yaw, 0 });
            const dx::Coords aim = dx::rotationAxes(dx::pawn::ViewRotation(player));
            const dx::Coords item = dx::rotationAxes(rotation);
            auto turn = [&](const dx::Vector& v) {
                return dx::untransformVector(front, dx::transformVector(aim, v));
            };
            dx::actor::Location(actor) = vrHeadCamera.location + dx::untransformVector(front, VrBareItem);
            dx::actor::Rotation(actor) = dx::actorselect::rotatorFromAxes({ {}, turn(item.xAxis), turn(item.yAxis), turn(item.zAxis) });
            dx::actor::DrawScale(actor) = size * VrBareScale;
        } else if (player && vrHands[1].tracked && vrOwnsView(player)) {
            // The game shows a right hand. A left-handed player gets its mirror image.
            vrMirrorsItem = vrLeftHanded;
            const float side = vrMirrorsItem ? -1.0f : 1.0f;
            const vr::EyeCamera hand = vr::composeEye(vrBodyLocation(player), vrViewYaw(player), vrAnchor, vrHands[1].aim);
            const dx::Vector eyes = dx::actor::Location(player) + dx::Vector { 0, 0, dx::pawn::EyeHeight(player) };
            const dx::Coords aim = dx::rotationAxes(dx::pawn::ViewRotation(player));
            const dx::Coords item = dx::rotationAxes(rotation);
            auto turn = [&](const dx::Vector& v) {
                const dx::Vector seen = dx::transformVector(aim, v);
                return dx::untransformVector(hand.axes, { seen.x, seen.y * side, seen.z });
            };
            // The mesh itself is mirrored when it is drawn.
            const dx::Coords turned { {}, turn(item.xAxis), turn(item.yAxis) * side, turn(item.zAxis) };
            dx::Vector offset = dx::transformVector(aim, location - eyes) - vrGrip;
            offset.y *= side;
            dx::actor::Location(actor) = hand.location + dx::untransformVector(hand.axes, offset);
            dx::actor::Rotation(actor) = dx::actorselect::rotatorFromAxes(turned);
            vrFindLaserMount(actor);
            vrMeasureItem(actor);
            const dx::Coords seen { {}, dx::transformVector(aim, item.xAxis), dx::transformVector(aim, item.yAxis), dx::transformVector(aim, item.zAxis) };
            free = game::vrgun::freeHand(dx::cast<dx::UMesh>(dx::actor::Mesh(actor)), dx::transformVector(aim, location - eyes) - vrGrip, seen, size);
            if (vrEnhanced) {
                drawVrGunParts(actor, eye, vrCloaked(player));
            }
        }
        // A silencer hides the flash.
        dx::UObject* flash = nullptr;
        const uint32_t* silenced = vrEnhanced ? vrField<uint32_t>(actor, "bHasSilencer") : nullptr;
        if (silenced && *silenced) {
            std::swap(flash, dx::actor::MultiSkins(actor, 2));
        }
        auto draw = [&] {
            if (player && vrEnhanced && vrCloaked(player)) {
                drawVrCloaked(actor, eye);
            } else {
                renderer->drawEyeActor(actor, eye, vrMirrorsItem);
            }
        };
        dx::UObject* const model = dx::actor::Mesh(actor);
        if (free) {
            dx::actor::Mesh(actor) = free->gun;
        }
        draw();
        if (free && vrHands[0].tracked) {
            const dx::Name sequence = dx::actor::AnimSequence(actor);
            const float frame = dx::actor::AnimFrame(actor);
            dx::actor::AnimSequence(actor) = dx::Name("Still");
            dx::actor::AnimFrame(actor) = 0;
            dx::actor::Mesh(actor) = free->hand;
            placeVrFreeHand(actor, *free, vr::composeEye(vrBodyLocation(player), vrViewYaw(player), vrAnchor, vrHands[0].aim));
            draw();
            dx::actor::AnimSequence(actor) = sequence;
            dx::actor::AnimFrame(actor) = frame;
        }
        dx::actor::Mesh(actor) = model;
        if (flash) {
            dx::actor::MultiSkins(actor, 2) = flash;
        }
        dx::actor::Location(actor) = location;
        dx::actor::Rotation(actor) = rotation;
        dx::actor::DrawScale(actor) = size;
    }

    // The arm in the model is a left one. A left-handed player gets its mirror image on the right.
    void VrPlay::placeVrFreeHand(dx::UObject* actor, const game::vrgun::FreeHand& free, const vr::EyeCamera& hand)
    {
        const float side = vrMirrorsItem ? -1.0f : 1.0f;
        auto world = [&](const dx::Vector& v) { return dx::untransformVector(hand.axes, { v.x, v.y * side, v.z }); };
        // The mesh itself is mirrored when it is drawn.
        dx::actor::Rotation(actor) = dx::actorselect::rotatorFromAxes({ {}, world(free.axes.xAxis), world(free.axes.yAxis) * side, world(free.axes.zAxis) });
        dx::actor::Location(actor) = hand.location + world(free.offset) - dx::actor::PrePivot(actor);
    }

    // Remembers where the muzzle and other places of the item in the hand are in the world.
    void VrPlay::vrMeasureItem(dx::UObject* item)
    {
        const auto* mesh = dx::cast<dx::UMesh>(dx::actor::Mesh(item));
        if (!mesh) {
            return;
        }
        std::vector<dx::Vector> pose;
        mesh->framePose(dx::actor::AnimSequence(item), dx::actor::AnimFrame(item), pose);
        const game::vrgun::GunPlaces places = game::vrgun::findPlaces(mesh, pose);
        const dx::Coords axes = dx::rotationAxes(dx::actor::Rotation(item));
        const dx::Vector origin = dx::actor::Location(item) + dx::actor::PrePivot(item);
        const float size = dx::actor::DrawScale(item);
        auto turn = [&](const dx::Vector& v) { return dx::untransformVector(axes, { v.x, vrMirrorsItem ? -v.y : v.y, v.z }); };
        vrItem.actor = item;
        vrItem.time = world->timeSeconds;
        vrItem.muzzle = origin + turn(places.muzzle) * size;
        vrItem.port = origin + turn(places.port) * size;
        vrItem.scope = origin + turn(places.scope) * size;
        vrItem.axes = { {}, turn(places.axes.xAxis), turn(places.axes.yAxis), turn(places.axes.zAxis) };
        vrItem.silencerScale = places.silencerScale * size;
        vrItem.scopeScale = places.scopeScale * size;
    }

    // The game changes nothing on a gun that has been modded. In VR the silencer, laser and scope can be seen.
    void VrPlay::drawVrGunParts(dx::UObject* gun, const dx::EyeView& eye, bool cloaked)
    {
        auto has = [&](const char* name) {
            const uint32_t* value = vrField<uint32_t>(gun, name);
            return value && *value;
        };
        if (vrItem.silencerScale > 0 && has("bHasSilencer")) {
            drawVrGunPart(gun, game::vrgun::silencerMesh(), vrItem.muzzle, vrItem.silencerScale, eye, cloaked);
        }
        if (vrItem.scopeScale > 0 && has("bHasScope")) {
            drawVrGunPart(gun, game::vrgun::scopeMesh(), vrItem.scope, vrItem.scopeScale, eye, cloaked);
        }
        if (has("bHasLaser") && vrFindLaserPlace(gun)) {
            const auto* mesh = dx::cast<dx::UMesh>(dx::actor::Mesh(gun));
            const float scale = mesh && mesh->name == dx::Name("SniperRifle") ? 1.6f : 1.0f;
            drawVrGunPart(gun, game::vrgun::laserMesh(), vrLaserMount, scale * dx::actor::DrawScale(gun), eye, cloaked);
        }
    }

    void VrPlay::drawVrGunPart(dx::UObject* gun, dx::UMesh* mesh, const dx::Vector& place, float scale, const dx::EyeView& eye, bool cloaked)
    {
        // Never part of the level, so it is not saved with the game.
        if (!vrGunPart) {
            vrGunPart = dx::objects::newObject(dx::objects::findClass("Engine.Effects"), dx::objects::packageObject(dx::Name("Transient")), dx::Name(), 0);
        }
        constexpr uint8_t drawnAsMesh = 2;
        constexpr uint8_t solid = 1;
        dx::actor::Level(vrGunPart) = dx::actor::Level(gun);
        dx::actor::XLevel(vrGunPart) = dx::actor::XLevel(gun);
        dx::region(vrGunPart) = dx::region(gun);
        dx::actor::DrawType(vrGunPart) = drawnAsMesh;
        dx::actor::Style(vrGunPart) = solid;
        dx::actor::Mesh(vrGunPart) = mesh;
        dx::actor::Location(vrGunPart) = place;
        // Both sides of a part are the same, so it needs no mirror image, only axes that belong together.
        dx::Coords axes = vrItem.axes;
        axes.yAxis = axes.yAxis * (vrMirrorsItem ? -1.0f : 1.0f);
        dx::actor::Rotation(vrGunPart) = dx::actorselect::rotatorFromAxes(axes);
        dx::actor::DrawScale(vrGunPart) = scale;
        dx::actor::ScaleGlow(vrGunPart) = dx::actor::ScaleGlow(gun);
        dx::actor::AmbientGlow(vrGunPart) = dx::actor::AmbientGlow(gun);
        if (cloaked) {
            drawVrCloaked(vrGunPart, eye);
        } else {
            renderer->drawEyeActor(vrGunPart, eye);
        }
    }

    float VrPlay::vrChance()
    {
        return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
    }

    dx::Vector VrPlay::vrMouth() const
    {
        const dx::Coords& head = vrHeadCamera.axes;
        return vrHeadCamera.location + head.xAxis * (16.0f + vrChance() * 4.0f) - head.zAxis * 8.0f + head.yAxis * (vrChance() * 8.0f - 4.0f);
    }

    // Medkits and bioelectric cells only make a sound in the game.
    void VrPlay::vrHearItem(std::string_view sound)
    {
        const bool heals = sound.find("MedicalHiss") != std::string_view::npos;
        if (heals || sound.find("BioElectricHiss") != std::string_view::npos) {
            vrUsedAt = world->timeSeconds;
            vrUsedColour = heals ? dx::Vector { 0.12f, 0.36f, 0.85f } : dx::Vector { 0.75f, 0.52f, 0.10f };
        }
    }

    // A rebreather lets out a stream of bubbles with every breath.
    void VrPlay::vrBreathe(dx::UObject* player)
    {
        dx::UObject* zone = reinterpret_cast<const dx::PointRegion*>(dx::pawn::HeadRegion(player))->zone;
        dx::UClass* bubble = dx::objects::findClass("DeusEx.AirBubble");
        const double now = world->timeSeconds;
        if (!zone || !dx::zoneinfo::bWaterZone(zone) || !bubble || std::fmod(now, 2.8) > 1.0 || std::abs(now - vrBubbleAt) < 0.07 || !vrWearing(player, "DeusEx.Rebreather")) {
            return;
        }
        vrBubbleAt = now;
        // The valves are on both sides of the mask.
        const float side = vrChance() < 0.5f ? -5.0f : 5.0f;
        world->spawn(bubble, player, {}, vrMouth() + vrHeadCamera.axes.yAxis * side, {}, nullptr, false);
    }

    bool VrPlay::vrWearing(dx::UObject* player, const char* name)
    {
        dx::UClass* wanted = dx::objects::findClass(name);
        if (!wanted) {
            return false;
        }
        dx::vm::Call wearing(player, dx::Name("UsingChargedPickup"));
        wearing.obj(wanted).run();
        return wearing.returnValue() && *reinterpret_cast<const uint32_t*>(wearing.returnValue()) != 0;
    }

    // The cloak augmentation or adaptive armour hides the player from people.
    bool VrPlay::vrCloaked(dx::UObject* player)
    {
        dx::UClass* cloak = dx::objects::findClass("DeusEx.AugCloak");
        dx::UObject* system = dx::deusexplayer::AugmentationSystem(player);
        if (cloak && system && !system->destroyed) {
            dx::vm::Call level(system, dx::Name("GetAugLevelValue"));
            level.obj(cloak).run();
            if (level.returnValue() && *reinterpret_cast<const float*>(level.returnValue()) >= 0.0f) {
                return true;
            }
        }
        return vrWearing(player, "DeusEx.AdaptiveArmor");
    }

    // The game gives the player's own cloak no look. Here the hand and what it holds get the moving static
    // of its cloaked enemies, but brighter, so that they can still be used.
    void VrPlay::drawVrCloaked(dx::UObject* actor, const dx::EyeView& eye, float brightness)
    {
        // The game's numbers for a see-through surface and a see-through object.
        constexpr uint32_t translucentFlag = 4;
        constexpr uint8_t translucentStyle = 3;
        static const std::string staticName = "Effects.UserInterface.WhiteStatic";
        dx::UObject* shimmer = dx::objects::loadObject(staticName, dx::objects::findClass("Engine.Texture"));
        const auto* mesh = dx::cast<dx::UMesh>(dx::actor::Mesh(actor));
        if (!shimmer || !mesh) {
            renderer->drawEyeActor(actor, eye, vrMirrorsItem);
            return;
        }
        // Parts that glow, such as the muzzle flash, stay as they are.
        std::array<bool, 8> glows {};
        for (const dx::MeshTriangle& triangle : mesh->triangles()) {
            if (triangle.textureIndex >= 0 && triangle.textureIndex < 8 && (triangle.polyFlags & translucentFlag)) {
                glows[static_cast<size_t>(triangle.textureIndex)] = true;
            }
        }
        std::array<dx::UObject*, 8> skins {};
        for (int i = 0; i < 8; i++) {
            dx::UObject*& skin = dx::actor::MultiSkins(actor, i);
            skins[static_cast<size_t>(i)] = skin;
            if (!glows[static_cast<size_t>(i)] && !(skin && skin->name == dx::Name("BlackMaskTex"))) {
                skin = shimmer;
            }
        }
        dx::UObject* skin = dx::actor::Skin(actor);
        const uint8_t style = dx::actor::Style(actor);
        const float glow = dx::actor::ScaleGlow(actor);
        const uint32_t unlit = dx::actor::bUnlit(actor);
        dx::actor::Skin(actor) = shimmer;
        dx::actor::Style(actor) = translucentStyle;
        dx::actor::ScaleGlow(actor) = brightness;
        dx::actor::bUnlit(actor) = 1;
        renderer->drawEyeActor(actor, eye, vrMirrorsItem);
        for (int i = 0; i < 8; i++) {
            dx::actor::MultiSkins(actor, i) = skins[static_cast<size_t>(i)];
        }
        dx::actor::Skin(actor) = skin;
        dx::actor::Style(actor) = style;
        dx::actor::ScaleGlow(actor) = glow;
        dx::actor::bUnlit(actor) = unlit;
    }

    // Where the beam leaves a held gun whose laser is on: a mount under the barrel. The crossbow's is on top,
    // because the fist is in front of the stock.
    bool VrPlay::vrFindLaserPlace(dx::UObject* gun)
    {
        struct Mount {
            const char* mesh;
            // Two corners of the model that the mount moves with, and its place from the middle between them.
            int32_t corners[2];
            dx::Vector offset;
        };
        static const std::array<Mount, 6> mounts { {
            { "Glock", { 42, 42 }, { -0.8f, 1.5f, -0.6f } },
            { "StealthPistol", { 142, 143 }, { 0.5f, 0, 0 } },
            { "AssaultGun", { 227, 227 }, { -0.2f, 0.4f, -0.3f } },
            { "SniperRifle", { 52, 128 }, { -1.0f, 0, -0.4f } },
            { "PlasmaRifle", { 55, 58 }, { 0, 0, -0.3f } },
            { "MiniCrossbow", { 118, 118 }, { -0.4f, -0.4f, 0.5f } },
        } };
        const auto* mesh = dx::cast<dx::UMesh>(dx::actor::Mesh(gun));
        const auto mount = std::find_if(mounts.begin(), mounts.end(), [&](const Mount& m) { return mesh && mesh->name == dx::Name(m.mesh); });
        if (mount == mounts.end() || mesh->frameVerts <= std::max(mount->corners[0], mount->corners[1])) {
            return false;
        }
        std::vector<dx::Vector> pose;
        mesh->framePose(dx::actor::AnimSequence(gun), dx::actor::AnimFrame(gun), pose);
        dx::Vector place = (pose[static_cast<size_t>(mount->corners[0])] + pose[static_cast<size_t>(mount->corners[1])]) * 0.5f + mount->offset;
        place.y *= vrMirrorsItem ? -1.0f : 1.0f;
        const dx::Vector turned = dx::untransformVector(dx::rotationAxes(dx::actor::Rotation(gun)), place);
        vrLaserMount = dx::actor::Location(gun) + dx::actor::PrePivot(gun) + turned * dx::actor::DrawScale(gun);
        return true;
    }

    void VrPlay::vrFindLaserMount(dx::UObject* gun)
    {
        dx::UClass* gunClass = dx::objects::findClass("DeusEx.DeusExWeapon");
        if (vrEnhanced && gunClass && gun->cls->isChildOf(gunClass) && dx::deusexweapon::bLasing(gun) && vrFindLaserPlace(gun)) {
            vrLaserGun = gun;
        }
    }

    // The game shows only the laser's dot. In VR a faint beam leads to it from the gun.
    void VrPlay::drawVrBeam(const dx::EyeView& eye)
    {
        dx::UObject** emitter = vrField<dx::UObject*>(vrLaserGun, "Emitter");
        const uint32_t* lit = emitter ? vrField<uint32_t>(*emitter, "bIsOn") : nullptr;
        dx::UObject** dot = lit && *lit ? vrField<dx::UObject*>(*emitter, "spot") : nullptr;
        if (dot && *dot && !(*dot)->destroyed && (*dot)->data) {
            renderer->drawEyeBeam(vrLaserMount, dx::actor::Location(*dot), VrBeamColour, eye);
        }
    }
}
