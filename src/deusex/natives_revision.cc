#include "deusex/natives_revision.h"

#include "audio/audio.h"
#include "core/config.h"
#include "core/objects.h"
#include "core/vm.h"
#include "engine/world.h"

#include <filesystem>
#include <string>

// The music functions that the mod Revision adds to DXOgg.
namespace dx::additions {
    namespace {
        constexpr uint8_t Instant = 1;
        constexpr uint8_t Segue = 2;
        constexpr uint8_t FastFade = 4;

        struct Playing {
            std::string intro;
            std::string loop;
            // A new level announces its music.
            bool arriving = false;
        };

        Playing& playing()
        {
            static Playing instance;
            return instance;
        }

        std::filesystem::path musicFile(const std::string& name)
        {
            if (name.empty()) {
                return {};
            }
            std::string directory = config::system().get("Core.System", "OggPath").value_or("..\\Music");
            if (!directory.empty() && directory.back() != '\\' && directory.back() != '/') {
                directory += '\\';
            }
            return config::findFile(directory + name);
        }

        // Music of Revision goes on from one level to the next, so it belongs to no actor.
        void play(UObject* owner, const std::string& intro, const std::string& loop, int32_t position, uint8_t transition)
        {
            // Two levels in a row with the same music: it goes on.
            if (playing().arriving && !loop.empty() && playing().intro == intro && playing().loop == loop) {
                return;
            }
            playing().intro = intro;
            playing().loop = loop;
            audio::playOgg(owner, musicFile(intro), musicFile(loop), static_cast<float>(position), transition == Segue ? FastFade : transition);
        }

        // Revision keeps the actor that chooses the music in the level "Entry", which the original engine never closes.
        // Here it stands in the level that is played. The next level gets a new one, and saved games do without it.
        void provideMusicManager(World& world, UObject* player)
        {
            static UClass* const manager = [] {
                UClass* found = objects::findClass("DXOgg.DXOggMusicManager");
                if (!found || !found->findFunction(Name("SetCurrentOggWithVolume"))) {
                    return static_cast<UClass*>(nullptr);
                }
                found->classFlags |= CLASS_Transient;
                return found;
            }();
            if (!manager) {
                return;
            }
            for (const UObject* each : world.actors) {
                if (each && !each->destroyed && each->cls == manager) {
                    return;
                }
            }
            if (!world.spawn(manager, nullptr, Name(), {}, {}, nullptr, true)) {
                return;
            }
            // Tells it the music of this level. The mod does that itself on arrival, but not after loading a game.
            if (vm::Call setUp(world.gameInfo, Name("SetupMusic")); world.gameInfo && setUp.valid()) {
                playing().arriving = true;
                setUp.obj(player).run();
                playing().arriving = false;
            }
        }

        void getEntryLevel(UObject* self, Frame& stack, void* result)
        {
            vm::finish(stack);
            World* world = World::current;
            if (world && world->levelInfo) {
                provideMusicManager(*world, self);
            }
            vm::ret<UObject*>(result, world ? world->levelInfo : nullptr);
        }

        void setCurrentOgg(UObject* self, Frame& stack, void*)
        {
            const std::string intro = vm::get<std::string>(stack);
            const std::string loop = vm::get<std::string>(stack);
            const int32_t position = vm::get<int32_t>(stack);
            const uint8_t transition = vm::get<uint8_t>(stack);
            vm::finish(stack);
            const bool revision = self && self->cls->findFunction(Name("SetCurrentOggWithVolume"));
            play(revision ? nullptr : self, intro, loop, position, transition);
        }

        // The mod always asks for full volume.
        void setCurrentOggWithVolume(UObject*, Frame& stack, void*)
        {
            const std::string intro = vm::get<std::string>(stack);
            const std::string loop = vm::get<std::string>(stack);
            const int32_t position = vm::get<int32_t>(stack);
            const uint8_t transition = vm::get<uint8_t>(stack);
            vm::get<float>(stack);
            vm::finish(stack);
            play(nullptr, intro, loop, position, transition);
        }

        void stopPlayback(UObject*, Frame& stack, void*)
        {
            vm::finish(stack);
            play(nullptr, "", "", 0, Instant);
        }

        void checkFiles(UObject*, Frame& stack, void* result)
        {
            const std::string intro = vm::get<std::string>(stack);
            const std::string loop = vm::get<std::string>(stack);
            vm::finish(stack);
            const auto there = [](const std::string& name) { return name.empty() || !musicFile(name).empty(); };
            vm::retBool(result, there(intro) && there(loop));
        }

        void nextIntro(UObject*, Frame& stack, void* result)
        {
            vm::finish(stack);
            vm::ret<std::string>(result, playing().intro);
        }

        void nextLoop(UObject*, Frame& stack, void* result)
        {
            vm::finish(stack);
            vm::ret<std::string>(result, playing().loop);
        }
    }

    void registerRevisionNatives()
    {
        vm::registerNative("PlayerPawn", "GetEntryLevel", getEntryLevel);
        vm::registerNative("DXOgg", "SetCurrentOgg", setCurrentOgg);
        vm::registerNative("DXOgg", "SetCurrentOggWithVolume", setCurrentOggWithVolume);
        vm::registerNative("DXOgg", "StopPlayback", stopPlayback);
        vm::registerNative("DXOgg", "CheckFiles", checkFiles);
        vm::registerNative("DXOgg", "GetNextOggFileIntro", nextIntro);
        vm::registerNative("DXOgg", "GetNextOggFileLoop", nextLoop);
    }
}
