#include "game/vr_play.h"
#include "game/vr_names.h"

namespace game {
    // Tech goggles, the vision augmentation and drink paint patterns over the flat screen. On the panel in front of
    // the player that would be a box, so they are kept off it and drawn over the whole view.
    void VrPlay::vrFindVision(dx::UObject* player)
    {
        vrVision = {};
        dx::UObject** hud = player ? vrField<dx::UObject*>(dx::extension::rootWindow(), "hud") : nullptr;
        dx::UObject** display = hud ? vrField<dx::UObject*>(*hud, "augDisplay") : nullptr;
        const uint32_t* active = display ? vrField<uint32_t>(*display, "bVisionActive") : nullptr;
        const int32_t* level = active ? vrField<int32_t>(*display, "visionLevel") : nullptr;
        const float* reach = active ? vrField<float>(*display, "visionLevelValue") : nullptr;
        if (active && *active && level && reach) {
            vrVision.on = true;
            vrVision.display = *display;
            vrVision.level = *level;
            vrVision.reach = *reach;
        }
        if (hud && *hud && dx::deusexplayer::drugEffectTimer(player) > 0) {
            vrVision.hud = *hud;
            vrVision.haze = dx::window::Background(*hud);
        }
    }

    void VrPlay::drawVrVision(dx::UObject* player, const dx::EyeView& eye)
    {
        dx::UClass* people = game::vrnames::cls("DeusEx.ScriptedPawn");
        dx::UClass* bodies = game::vrnames::cls("DeusEx.DeusExCarcass");
        dx::UClass* flesh = game::vrnames::cls("DeusEx.FleshFragment");
        if (vrVision.on && vrVision.level >= 1) {
            bool first = true;
            for (dx::UObject* actor : world->actors) {
                if (!actor || actor->destroyed || !actor->data || dx::actor::bHidden(actor)
                    || !((people && actor->cls->isChildOf(people)) || (bodies && actor->cls->isChildOf(bodies)) || (flesh && actor->cls->isChildOf(flesh)))) {
                    continue;
                }
                // Warm bodies: near ones through walls, others when in sight.
                const dx::Vector& place = dx::actor::Location(actor);
                if ((place - dx::actor::Location(player)).size() > vrVision.reach && !world->fastLineCheck(place, vrHeadCamera.location)) {
                    continue;
                }
                if (first) {
                    renderer->clearEyeDepth();
                    first = false;
                }
                drawVrCloaked(actor, eye, 2.0f);
            }
        }
        if (vrVision.on) {
            // The game makes green four times as strong and drops the rest. That is right for a box on a screen, but
            // glaring all around the player, and hides detail.
            renderer->tintEye({ 0.45f, 1.7f, 0.45f });
            renderer->tintEye({ 1.0f, 1.45f, 1.0f });
        }
        renderer->tintEye(dx::cast<dx::UTexture>(vrVision.haze), eye);
    }

    dx::UObject* VrPlay::vrAugmentation(dx::UObject* player, const char* name)
    {
        dx::UObject* system = player ? dx::deusexplayer::AugmentationSystem(player) : nullptr;
        dx::UClass* wanted = game::vrnames::cls(name);
        if (!system || system->destroyed || !wanted) {
            return nullptr;
        }
        dx::vm::Call found(system, dx::Name("FindAugmentation"));
        found.obj(wanted).run();
        return found.returnValue() ? *reinterpret_cast<dx::UObject**>(found.returnValue()) : nullptr;
    }

    bool VrPlay::vrAugmentationOn(dx::UObject* player, const char* name)
    {
        const uint32_t* active = vrField<uint32_t>(vrAugmentation(player, name), "bIsActive");
        return active && *active;
    }

    // The game's damage display knows what hit the player, from where, and that some of it was absorbed.
    void VrPlay::vrFindShieldHits(dx::UObject* player)
    {
        dx::UObject** hud = vrField<dx::UObject*>(dx::extension::rootWindow(), "hud");
        dx::UObject** display = hud ? vrField<dx::UObject*>(*hud, "damageDisplay") : nullptr;
        float* absorbed = display ? vrField<float>(*display, "absorptionPercent") : nullptr;
        const dx::UProperty* icons = absorbed ? (*display)->cls->findProperty(dx::Name("iconInfo")) : nullptr;
        if (!icons || !icons->structType) {
            return;
        }
        const dx::UProperty* activeField = icons->structType->findProperty(dx::Name("bActive"));
        const dx::UProperty* timeField = icons->structType->findProperty(dx::Name("initTime"));
        const dx::UProperty* yawField = icons->structType->findProperty(dx::Name("hitDir"));
        const dx::UProperty* middleField = icons->structType->findProperty(dx::Name("bHitCenter"));
        if (!activeField || !timeField || !yawField || !middleField) {
            return;
        }
        const float strength = 0.5f + 0.5f * std::clamp(*absorbed, 0.0f, 1.0f);
        const double now = world->timeSeconds;
        bool showing = false;
        for (size_t i = 0; i < vrHitTimes.size(); i++) {
            const uint8_t* icon = (*display)->propertyAddress(dx::Name("iconInfo"), static_cast<int32_t>(i));
            if (!icon || !*reinterpret_cast<const uint32_t*>(icon + activeField->offset)) {
                vrHitTimes[i] = -1;
                continue;
            }
            showing = true;
            const float time = *reinterpret_cast<const float*>(icon + timeField->offset);
            if (time == vrHitTimes[i]) {
                continue;
            }
            vrHitTimes[i] = time;
            // Electricity, fire and explosions, bullets, and the gas and radiation that a hazmat suit keeps out.
            // Burning hurts from everywhere, but the game shows those flames itself.
            const bool everywhere = *reinterpret_cast<const uint32_t*>(icon + middleField->offset) != 0;
            if (*absorbed <= 0.0f || i == 1 || (i == 2 && everywhere)) {
                continue;
            }
            const bool fumes = i >= 3 && i <= 5;
            if (fumes) {
                // A cloud hurts many times a second.
                if (now - vrFumesAt > 0.6 || now < vrFumesAt) {
                    vrFumesAt = now;
                    vrShieldHits.push_back({ {}, { 0.20f, 0.55f, 0.14f }, now, strength });
                }
                continue;
            }
            dx::Vector from;
            if (!everywhere) {
                const auto yaw = static_cast<int32_t>(*reinterpret_cast<const float*>(icon + yawField->offset));
                from = dx::rotationVector({ 0, (dx::actor::Rotation(player).yaw + yaw) & 65535, 0 });
            }
            const dx::Vector color = i == 6 ? dx::Vector { 0.30f, 0.45f, 0.70f } : i == 0 ? dx::Vector { 0.15f, 0.55f, 0.70f } : dx::Vector { 0.70f, 0.38f, 0.12f };
            vrShieldHits.push_back({ from, color, now, strength });
        }
        // Turret bullets have no icon in the game. Without one its number is never shown, only kept.
        if (!showing && *absorbed > 0.0f) {
            *absorbed = 0.0f;
            vrShieldHits.push_back({ {}, { 0.30f, 0.45f, 0.70f }, now, strength });
        }
        std::erase_if(vrShieldHits, [&](const game::vreffects::ShieldHit& hit) {
            return now < hit.start || now - hit.start >= static_cast<double>(game::vreffects::ShieldSeconds);
        });
        constexpr size_t most = 4;
        if (vrShieldHits.size() > most) {
            vrShieldHits.erase(vrShieldHits.begin(), vrShieldHits.end() - static_cast<std::ptrdiff_t>(most));
        }
    }

    // What the active augmentations look like in this frame, the same for both eyes.
    void VrPlay::vrUpdateEffects(dx::UObject* player, bool playing)
    {
        vrHealGlow = 0;
        vrStreaks = 0;
        if (!vrEnhanced || !player) {
            vrShieldHits.clear();
            vrHealedAt = -10;
            return;
        }
        const double now = world->timeSeconds;
        if (vrHealedAt > now) {
            vrHealedAt = -10;
        }
        if (vrAugmentationOn(player, "DeusEx.AugHealing")) {
            vrHealedAt = now;
        }
        if (!playing) {
            return;
        }
        vrFindShieldHits(player);
        vrBreathe(player);
        vrHealGlow = std::clamp(1.0f - static_cast<float>(now - vrHealedAt) * 2.0f, 0.0f, 1.0f);
        vrVelocity = dx::actor::Velocity(player);
        const float speed = std::sqrt(vrVelocity.dot(vrVelocity));
        vrTravelled = std::fmod(vrTravelled + speed * std::min(vrSession->frameDelta(), 0.05f), 42000.0f);
        if (vrAugmentationOn(player, "DeusEx.AugSpeed")) {
            vrStreaks = std::clamp((speed - 180.0f) / 220.0f, 0.0f, 1.0f);
        }
    }

    void VrPlay::drawVrEffects(dx::UObject* player, const dx::EyeView& eye)
    {
        std::vector<dx::GlowPoint> glow;
        for (const game::vreffects::ShieldHit& hit : vrShieldHits) {
            game::vreffects::addShieldHit(glow, hit, eye.headLocation, world->timeSeconds);
        }
        if (vrHealGlow > 0.0f && vrHands[1].tracked) {
            const vr::EyeCamera hand = vr::composeEye(vrBodyLocation(player), vrViewYaw(player), vrAnchor, vrHands[1].aim);
            const float beat = 0.5f - 0.5f * std::cos(static_cast<float>(std::fmod(world->timeSeconds, 1.0)) * 2.0f * dx::Pi);
            game::vreffects::addHandGlow(glow, hand.location, eye.location, { 0.10f, 0.30f, 0.75f }, vrHealGlow * (0.25f + 0.75f * beat));
        }
        const auto since = static_cast<float>(world->timeSeconds - vrUsedAt);
        if (since >= 0.0f && since < 1.2f && vrHands[1].tracked) {
            const vr::EyeCamera hand = vr::composeEye(vrBodyLocation(player), vrViewYaw(player), vrAnchor, vrHands[1].aim);
            game::vreffects::addHandGlow(glow, hand.location, eye.location, vrUsedColour, since < 0.15f ? since / 0.15f : 1.0f - (since - 0.15f) / 1.05f);
        }
        dx::UObject* held = dx::deusexplayer::inHand(player);
        if (held && !held->destroyed && held == vrItem.actor && dx::vm::stateName(held) == dx::Name("UseIt")) {
            const bool pick = held->cls->name == dx::Name("Lockpick");
            if (pick || held->cls->name == dx::Name("Multitool")) {
                game::vreffects::addSparks(glow, vrItem.muzzle, eye.location, pick ? dx::Vector { 0.75f, 0.45f, 0.12f } : dx::Vector { 0.15f, 0.55f, 0.75f }, world->timeSeconds);
            }
        }
        game::vreffects::addSpeedStreaks(glow, eye.headLocation, vrHeadCamera.axes.xAxis, vrVelocity, vrTravelled, vrStreaks);
        renderer->drawEyeGlow(glow, eye);
    }

    void VrPlay::vrFindRays(dx::UObject* player)
    {
        std::vector<game::vrtracker::Ray> rays;
        if (vrTracker && player) {
            const dx::Vector body = dx::actor::Location(player);
            vrCompletion.update(*world, player, VrMetre);
            rays = vrCompletion.rays(body, VrMetre);
            // What is this close needs no pointing out, and the light would cover the crosshair.
            std::erase_if(rays, [&](const game::vrtracker::Ray& ray) {
                return (ray.end - body).size() <= VrRayNearest * VrMetre;
            });
            game::vrtracker::placeRays(rays, vrRays, body, VrMetre);
        }
        vrRays = std::move(rays);
    }

    void VrPlay::drawVrRays(const dx::EyeView& eye)
    {
        std::vector<dx::GlowPoint> glow;
        const float pixel = (eye.tanRight - eye.tanLeft) / static_cast<float>(vrSession->width());
        for (const game::vrtracker::Ray& ray : vrRays) {
            game::vrtracker::addRay(glow, ray, eye.location, eye.headLocation, pixel, VrMetre);
        }
        renderer->drawEyeGlow(glow, eye, true);
    }

    // Regeneration turns the whole view blue every second. The light on the hand says the same.
    dx::Vector VrPlay::vrFlashFog(dx::UObject* player) const
    {
        dx::Vector fog = dx::playerpawn::FlashFog(player);
        if (vrEnhanced && world->timeSeconds - vrHealedAt < 3.0) {
            dx::UObject* zone = reinterpret_cast<const dx::PointRegion*>(dx::pawn::HeadRegion(player))->zone;
            const float usual = dx::playerpawn::ConstantGlowFog(player).z + (zone ? dx::zoneinfo::ViewFog(zone).z : 0.0f);
            fog.z = std::min(fog.z, usual);
        }
        return fog;
    }
}
