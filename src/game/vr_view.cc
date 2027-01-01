#include "game/vr_play.h"
#include "game/vr_names.h"

namespace game {
    // World to HUD position, on the panel that hangs in front of the head.
    bool VrPlay::projectVr(const dx::Vector& location, float& pixelX, float& pixelY) const
    {
        const dx::Vector place = dx::transformVector(vrHeadCamera.axes, location - vrHeadCamera.location);
        if (place.x <= 1.0f) {
            return false;
        }
        pixelX = (0.5f + place.y / place.x * vrHudAway / VrHudWidth) * static_cast<float>(vr::Session::SheetWidth);
        pixelY = (0.5f - (place.z / place.x * vrHudAway + VrHudDrop) / VrHudHeight) * static_cast<float>(vr::Session::SheetHeight);
        return true;
    }

    // Distance from the camera to a body or object, and how far ahead and to the side it is.
    // Game characters fill only the middle of their collision cylinder.
    float VrPlay::vrGapTo(dx::UObject* actor, const dx::Vector& from, const dx::Vector& forward, float& ahead, float& aside) const
    {
        const dx::Vector offset = dx::actor::Location(actor) - from;
        const float radius = dx::isPawn(actor) ? 8.0f : dx::actor::CollisionRadius(actor);
        ahead = offset.x * forward.x + offset.y * forward.y;
        aside = std::max(std::fabs(offset.y * forward.x - offset.x * forward.y) - radius, 0.0f);
        const float level = std::max(std::hypot(offset.x, offset.y) - radius, 0.0f);
        const float height = std::max(std::fabs(offset.z) - dx::actor::CollisionHeight(actor), 0.0f);
        return std::hypot(level, height);
    }

    bool VrPlay::vrSolid(dx::UObject* actor, dx::UObject* player) const
    {
        if (!actor || actor->destroyed || !actor->data || dx::actor::bHidden(actor) || dx::actor::DrawType(actor) != dx::DT_Mesh) {
            return false;
        }
        if (actor == player) {
            return dx::pawn::bBehindView(player) != 0;
        }
        static const dx::Name decorationName("Engine.Decoration");
        return dx::isPawn(actor) || (actor->cls && actor->cls->isChildOf(game::vrnames::cls(decorationName.str())));
    }

    // The way to the nearest wall around a place, or less than zero inside of one.
    float VrPlay::vrRoomAt(const dx::Vector& place, dx::UObject* player) const
    {
        dx::CheckResult hit;
        if (world->pointCheck(hit, place, {}, player, false)) {
            return -1;
        }
        float room = VrShotRoom;
        for (int side = 0; side < 8; side++) {
            if (world->lineCheck(hit, place, place + dx::rotationVector({ 0, side * 8192, 0 }) * VrShotRoom, {}, player, dx::TRACE_World)) {
                room = std::min(room, hit.time * VrShotRoom);
            }
        }
        return room;
    }

    // Looks around the wanted place for the best one with room for a head, from which the same person can be seen.
    bool VrPlay::vrFindRoom(dx::UObject* player, const dx::Vector& camera, int32_t yaw, const dx::Vector& place, dx::Vector& shift, int32_t& turn) const
    {
        const dx::Vector forward = dx::rotationVector({ 0, yaw, 0 });
        float ahead = 0;
        float aside = 0;
        dx::UObject* subject = nullptr;
        float nearest = 12.0f * VrMetre;
        std::vector<dx::UObject*> around;
        for (dx::UObject* actor : world->actors) {
            if (!vrSolid(actor, player)) {
                continue;
            }
            const float gap = vrGapTo(actor, camera, forward, ahead, aside);
            if (gap < 5.0f * VrMetre) {
                around.push_back(actor);
            }
            if (dx::isPawn(actor) && ahead > 0 && aside < ahead && gap < nearest) {
                subject = actor;
                nearest = gap;
            }
        }
        const dx::Vector face = subject ? dx::actor::Location(subject) + dx::Vector { 0, 0, dx::actor::CollisionHeight(subject) * 0.75f } : dx::Vector {};
        dx::CheckResult hit;
        auto blocked = [&](const dx::Vector& from, const dx::Vector& to) { return world->lineCheck(hit, from, to, {}, player, dx::TRACE_World); };
        const bool inside = vrRoomAt(camera, player) < 0;
        const bool seen = subject && (inside || !blocked(camera, face));
        // Spots around the camera, and others that are as far from the person as the game wants it, up to a quarter circle away.
        std::vector<dx::Vector> spots { place };
        for (int ring = 1; ring <= 10; ring++) {
            for (int side = 0; side < 16; side++) {
                spots.push_back(place + dx::rotationVector({ 0, yaw + side * 4096, 0 }) * (static_cast<float>(ring) * 10.0f));
            }
        }
        auto wayTo = [&](const dx::Vector& from) {
            const dx::Vector way = dx::actor::Location(subject) - from;
            return dx::Vector { way.x, way.y, 0 };
        };
        const float wanted = subject ? std::max(wayTo(place).size(), VrPersonalSpace + 8.0f) : 0.0f;
        const int32_t scripted = subject ? dx::vectorRotation(wayTo(camera)).yaw : 0;
        for (int step = -8; subject && step <= 8; step++) {
            dx::Vector spot = dx::actor::Location(subject) - dx::rotationVector({ 0, scripted + step * 2048, 0 }) * wanted;
            spot.z = place.z;
            spots.push_back(spot);
        }
        float best = 1e9f;
        for (const dx::Vector& spot : spots) {
            // Whatever sees the person is on the right side of every wall.
            const float room = vrRoomAt(spot, player);
            if (room < 0 || (seen ? blocked(spot, face) : !inside && blocked(camera, spot))) {
                continue;
            }
            int32_t turned = 0;
            float cost = (VrShotRoom - room) * 3.0f;
            if (subject) {
                turned = static_cast<int16_t>(dx::vectorRotation(wayTo(spot)).yaw - scripted);
                cost += std::fabs(wayTo(spot).size() - wanted) + std::fabs(static_cast<float>(turned)) / 300.0f;
            } else {
                cost += (spot - place).size();
            }
            const dx::Vector look = dx::rotationVector({ 0, yaw + turned, 0 });
            for (dx::UObject* actor : around) {
                const float gap = vrGapTo(actor, spot, look, ahead, aside);
                if (ahead > 0 && aside < ahead) {
                    cost += std::max(VrPersonalSpace - gap, 0.0f) * 1.5f;
                    // Nobody should stand right in front of the person.
                    cost += subject && dx::isPawn(actor) && actor != subject && ahead < wayTo(spot).size() && aside < 2.0f ? 40.0f : 0.0f;
                }
            }
            if (cost < best) {
                best = cost;
                shift = spot - camera;
                turn = turned;
            }
        }
        return best < 1e9f;
    }

    // Cutscenes choose their own camera. Each new shot starts straight ahead of wherever the
    // player is facing, and steps back when somebody would stand in the player's face.
    void VrPlay::vrFollowShot(dx::UObject* player)
    {
        vrShotHidden.clear();
        if (!player || !world || vrOwnsView(player)) {
            vrShot = {};
            return;
        }
        const auto turned = static_cast<int16_t>(viewRotation.yaw - vrShot.yaw);
        const bool cut = !vrShot.active || (viewLocation - vrShot.camera).sizeSquared() > VrMetre * VrMetre || std::abs(static_cast<int>(turned)) > 2731;
        vrShot.camera = viewLocation;
        vrShot.yaw = viewRotation.yaw;
        if (cut) {
            vrShot.active = true;
            vrShot.back = 0;
            vrShot.settled = false;
            vrShot.shift = {};
            vrShot.turn = 0;
            vrShot.anchor.recenter(vrHead.position, vrHead.back);
            vrMenuPlaced = false;
        }
        // Security cameras and other remote views stay where they are.
        const bool staged = dx::deusexplayer::ConPlay(player) || !dx::playerpawn::ViewTarget(player);
        if (!staged || dx::pawn::Health(player) <= 0) {
            vrShot.moved = 0;
            return;
        }
        const dx::Vector forward = dx::rotationVector({ 0, viewRotation.yaw, 0 });
        float ahead = 0;
        float aside = 0;
        if (!vrShot.settled && vrShot.back < VrStepBack) {
            bool close = false;
            for (dx::UObject* actor : world->actors) {
                // Objects only count when a shot starts, so a moving camera glides past them.
                if (vrSolid(actor, player) && (cut || dx::isPawn(actor)) && vrGapTo(actor, viewLocation, forward, ahead, aside) < VrPersonalSpace
                    && ahead > 0 && aside < ahead) {
                    close = true;
                    break;
                }
            }
            if (close) {
                vrShot.back = cut ? VrStepBack : std::min(vrShot.back + VrStepBack * std::min(vrSession->frameDelta(), 0.05f), VrStepBack);
            }
        }
        vrShot.moved = vrShot.back;
        if (vrShot.back > 0) {
            // Stop short of walls.
            constexpr float margin = 20.0f;
            const float reach = vrShot.back + margin;
            dx::CheckResult hit;
            if (world->lineCheck(hit, viewLocation, viewLocation - forward * reach, { 6, 6, 6 }, player, dx::TRACE_World)) {
                vrShot.moved = std::clamp(hit.time * reach - margin, 0.0f, vrShot.back);
            }
        }
        // In conversations the game does not mind a camera in a wall, or right in front of one.
        if (cut && dx::deusexplayer::ConPlay(player)) {
            const dx::Vector place = viewLocation - forward * vrShot.moved;
            if ((vrRoomAt(place, player) < VrShotRoom * 0.65f || vrShot.moved < vrShot.back * 0.6f)
                && vrFindRoom(player, viewLocation, viewRotation.yaw, place, vrShot.shift, vrShot.turn)) {
                vrShot.settled = true;
                vrShot.back = 0;
                vrShot.moved = 0;
            }
        }
        if (vrShot.back > 0 || vrShot.settled) {
            // Close-ups are taken from between two people. Whoever was behind the camera and is
            // now around it is left out of the picture.
            const dx::Vector place = viewLocation - forward * vrShot.moved + vrShot.shift;
            for (dx::UObject* actor : world->actors) {
                if (vrSolid(actor, player) && dx::isPawn(actor)) {
                    vrGapTo(actor, viewLocation, forward, ahead, aside);
                    if (ahead <= 0 && vrGapTo(actor, place, forward, ahead, aside) < VrPersonalSpace) {
                        vrShotHidden.push_back(actor);
                    }
                }
            }
            const size_t people = vrShotHidden.size();
            for (dx::UObject* actor : world->actors) {
                if (people && actor && !actor->destroyed && actor->data && !dx::actor::bHidden(actor)
                    && std::find(vrShotHidden.begin(), vrShotHidden.begin() + static_cast<std::ptrdiff_t>(people), dx::actor::Owner(actor)) != vrShotHidden.begin() + static_cast<std::ptrdiff_t>(people)) {
                    vrShotHidden.push_back(actor);
                }
            }
        }
        if (cut) {
            SDL_Log("DeusExXR_VR: shot at %.0f %.0f %.0f yaw %d, back %.0f of %.0f, moved aside %.0f %.0f, turned %d, left out %d", static_cast<double>(viewLocation.x),
                static_cast<double>(viewLocation.y), static_cast<double>(viewLocation.z), viewRotation.yaw & 65535,
                static_cast<double>(vrShot.moved), static_cast<double>(vrShot.back), static_cast<double>(vrShot.shift.x), static_cast<double>(vrShot.shift.y),
                vrShot.turn, static_cast<int>(vrShotHidden.size()));
        }
    }

    void VrPlay::renderVr()
    {
        profHudMs = 0.0f;
        frameWidth = vr::Session::SheetWidth;
        frameHeight = vr::Session::SheetHeight;
        dx::extension::setViewportSize(static_cast<float>(frameWidth), static_cast<float>(frameHeight));
        dx::extension::setAimMarksHidden(true);
        dx::Color mark;
        vrMarkSeen = dx::extension::takeAimMarkColor(mark);
        vrMarkColour = { 1, 1, 1, 0.9f };
        if (vrMarkSeen) {
            vrMarkColour = { static_cast<float>(mark.r) / 255.0f, static_cast<float>(mark.g) / 255.0f, static_cast<float>(mark.b) / 255.0f, 0.9f };
        }
        dx::extension::setBackdropHidden(true);
        dx::extension::setDialogueOnTop(true);
        // Text near the middle is easier to read, and streaming to a headset blurs the edges.
        dx::extension::setCutsceneDrop(VrCutsceneDrop);
        if (world) {
            renderer->setTime(world->timeSeconds);
        }
        renderer->setViewportTime(viewportTime);
        viewLocation = {};
        viewRotation = {};
        viewFov = 90;
        const bool hasView = world && world->calcView(viewLocation, viewRotation, viewFov);
        std::array<vr::EyePose, 2> poses;
        if (vrLocateEyes(poses)) {
            vrHead = poses[0];
            vrHead.position = (poses[0].position + poses[1].position) * 0.5f;
            dx::UObject* player = world ? world->player() : nullptr;
            if (player && player->destroyed) {
                player = nullptr;
            }
            dx::UObject* viewActor = nullptr;
            if (player && !dx::pawn::bBehindView(player)) {
                viewActor = dx::playerpawn::ViewTarget(player) ? dx::playerpawn::ViewTarget(player) : player;
            }
            dx::UObject* hero = vrPlayer();
            if (hasView) {
                vrFollowShot(hero);
            }
            if (hero) {
                vrTrackLean(hero);
            }
            const int32_t straight = vrViewYaw(hero);
            const int32_t yaw = straight + vrShot.turn;
            const dx::Vector body = vrBodyLocation(player) - dx::rotationVector({ 0, straight, 0 }) * vrShot.moved + vrShot.shift;
            const vr::Anchor& anchor = vrShot.active ? vrShot.anchor : vrAnchor;
            vrHeadCamera = vr::composeEye(body, yaw, anchor, vrHead);
            const bool aiming = hasView && vrPlaying(hero);
            dx::UObject* scope = aiming ? vrScopeView(hero) : nullptr;
            if (aiming) {
                const dx::Vector start = dx::actor::Location(hero) + dx::Vector { 0, 0, dx::pawn::EyeHeight(hero) };
                vrTarget = start + dx::rotationVector(dx::pawn::ViewRotation(hero)) * 8192.0f;
                dx::CheckResult hit;
                if (world->lineCheck(hit, start, vrTarget, {}, hero, dx::TRACE_AllColliding | dx::TRACE_OnlyProjActor)) {
                    vrTarget = hit.location;
                }
                dx::UObject** lit = vrField<dx::UObject*>(hero, "FrobTarget");
                if (lit && !scope && vrHands[1].tracked) {
                    const dx::Vector hand = vr::composeEye(vrBodyLocation(hero), yaw, vrAnchor, vrHands[1].aim).location;
                    dx::UObject* item = vrItemAt(hero, vrTarget, vrHeadCamera.location, hand, !*lit);
                    dx::UClass* items = game::vrnames::cls("Engine.Inventory");
                    // People come first, as in the game, and so does something smaller, like a button.
                    const bool keep = *lit && (dx::isPawn(*lit) || (items && !(*lit)->isA(items) && dx::actor::CollisionRadius(*lit) < dx::actor::CollisionRadius(item ? item : *lit)));
                    if (item && !keep) {
                        *lit = item;
                    }
                }
            }
            dx::UObject* canvasActor = hasView && player ? canvas(frameWidth, frameHeight) : nullptr;
            if (canvasActor) {
                static const dx::Name namePreRender("PreRender");
                dx::vm::Call(player, namePreRender).obj(canvasActor).run();
            }
            vrUpdateEffects(hero, aiming);
            vrFindRays(aiming ? hero : nullptr);
            vrFindVision(aiming ? hero : nullptr);
            for (dx::UObject* actor : vrShotHidden) {
                dx::actor::bHidden(actor) = 1;
            }
            if (vrSession->drawsBothEyes() && !renderer->setBothEyes(true)) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "DeusExXR_VR: drawing one eye at a time");
                vrBothFailed = true;
                vrSession->drawEyesApart();
            }
            const bool both = vrSession->drawsBothEyes();
            for (size_t i = 0; i < (both ? 1 : poses.size()); i++) {
                if (both ? vrSession->beginEyes() : vrSession->beginEye(i)) {
                    if (i == 0) {
                        renderer->beginFrame(vrSession->width(), vrSession->height());
                    } else {
                        renderer->beginSecondEye(vrSession->width(), vrSession->height());
                    }
                    if (hasView) {
                        const auto lookThrough = [&](const vr::EyePose& pose) {
                            const vr::EyeCamera camera = vr::composeEye(body, yaw, anchor, pose);
                            dx::EyeView result;
                            result.location = camera.location;
                            result.axes = camera.axes;
                            result.headLocation = vrHeadCamera.location;
                            result.tanLeft = pose.tanLeft;
                            result.tanRight = pose.tanRight;
                            result.tanUp = pose.tanUp;
                            result.tanDown = pose.tanDown;
                            return result;
                        };
                        dx::EyeView eye = lookThrough(poses[i]);
                        const std::array<dx::EyeView, 2> eyes { eye, lookThrough(poses[1]) };
                        if (both) {
                            eye.location = vrHeadCamera.location;
                            eye.axes = vrHeadCamera.axes;
                            eye.eyes = eyes.data();
                        }
                        renderer->drawEye(world->level, world->actors, eye, viewActor);
                        // The headset shows its own controllers while the game is paused.
                        if (canvasActor && viewActor && !vrAway) {
                            // Held items draw themselves from script. Flat drawing there would land in the
                            // eye picture, so it is switched off.
                            static const dx::Name nameRenderOverlays("RenderOverlays");
                            dx::CanvasHooks& hooks = dx::canvasHooks();
                            hooks.target = nullptr;
                            vrEye = &eye;
                            vrLaserGun = nullptr;
                            // Drink narrows the flat game's view, and guns are left out of a narrowed view. The headset's
                            // view never narrows.
                            const bool narrowed = hero && !scope && dx::deusexplayer::drugEffectTimer(hero) > 0;
                            const float angle = narrowed ? dx::pawn::FovAngle(hero) : 0;
                            const float wantedAngle = narrowed ? dx::playerpawn::DesiredFOV(hero) : 0;
                            if (narrowed) {
                                dx::pawn::FovAngle(hero) = dx::playerpawn::DefaultFOV(hero);
                                dx::playerpawn::DesiredFOV(hero) = dx::playerpawn::DefaultFOV(hero);
                            }
                            dx::vm::Call(viewActor, nameRenderOverlays).obj(canvasActor).run();
                            if (narrowed) {
                                dx::pawn::FovAngle(hero) = angle;
                                dx::playerpawn::DesiredFOV(hero) = wantedAngle;
                            }
                            vrEye = nullptr;
                            if (vrLaserGun) {
                                drawVrBeam(eye);
                            }
                            hooks.target = &renderer->canvas();
                        }
                        if (aiming) {
                            drawVrVision(hero, eye);
                        }
                        if (aiming && vrEnhanced) {
                            drawVrEffects(hero, eye);
                        }
                        if (!vrRays.empty() && !scope && !vrAway) {
                            drawVrRays(eye);
                        }
                        if (aiming && !scope && !vrAway && dx::deusexplayer::bCrosshairVisible(hero)) {
                            drawVrCrosshair(hero, eye);
                        }
                        if (player && player->isA(dx::engineClasses().playerPawn)) {
                            renderer->drawScreenFlash(dx::playerpawn::FlashScale(player), vrFlashFog(player));
                        }
                    }
                    renderer->endFrame();
                    saveVrShot(i == 0 ? "" : ".right.bmp", i);
                    if (both) {
                        saveVrShot(".right.bmp", 1);
                    }
                }
                if (both) {
                    vrSession->endEyes();
                    renderer->setBothEyes(false);
                } else {
                    vrSession->endEye(i);
                }
            }
            for (dx::UObject* actor : vrShotHidden) {
                dx::actor::bHidden(actor) = 0;
            }
            if (scope) {
                drawVrScope(hero, scope, viewActor);
            }
            const float hudStart = dx::profNowMs();
            drawVrSheet(player, canvasActor);
            drawVrTracker(hero);
            profHudMs = dx::profNowMs() - hudStart;
            pendingShot.clear();
        }
        vrSession->endFrame();
    }

    void VrPlay::canvasSize(int& width, int& height) const
    {
        width = vr::Session::SheetWidth;
        height = vr::Session::SheetHeight;
    }

    bool VrPlay::beginPicture(int width, int height)
    {
        return vrSession->beginPicture(width, height);
    }

    void VrPlay::drawPicture(const dx::Vector& location, const dx::Rotator& rotation, int width, int height, dx::UObject* viewActor)
    {
        dx::EyeView eye;
        eye.location = location;
        eye.headLocation = location;
        eye.axes = dx::rotationAxes(rotation);
        eye.tanUp = static_cast<float>(height) / static_cast<float>(width);
        eye.tanDown = -eye.tanUp;
        renderer->drawEye(world->level, world->actors, eye, viewActor);
    }

    void VrPlay::endPicture()
    {
        vrSession->endPicture();
    }
}
