// Stands in for the headset version in builds without it.
#include "game/vr_game.h"

namespace game {
    bool VrOptions::parse(int, char**, int&) { return false; }
    void VrDisplay::beforeStart(const VrOptions&) {}
    std::optional<int> VrDisplay::prepare(const VrOptions&, std::string&) { return std::nullopt; }
    std::unique_ptr<VrDisplay> VrDisplay::open(int, int, SDL_WindowFlags) { return nullptr; }
    void VrDisplay::startAgain() {}
    std::unique_ptr<VrGame> VrGame::create(VrDisplay&, const VrHost&) { return nullptr; }
    bool VrGame::testCommand(VrGame*, const VrHost&, const std::string&, const std::string&) { return false; }
}
