#include "game/vr_completion.h"

#include "core/config.h"
#include "core/objects.h"
#include "core/vm.h"
#include "deusex/deusex.h"
#include "engine/actor.h"
#include "engine/props_consys.h"
#include "engine/props_deusex.h"
#include "engine/props_engine.h"
#include "game/vr_tracker_data.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <unordered_map>

namespace game::vrcompletion {
    namespace {
        using vrtracker::AwardPlace;
        using vrtracker::AwardTalk;
        using vrtracker::LevelItems;
        using vrtracker::WeaponPlace;

        constexpr const char* RaysKey = "VRTrackerRays";
        constexpr const char* TypesKey = "VRTrackerTypes";

        // In metres. What the player picks from the list has rays at any distance.
        constexpr float SupplyReach = 25;
        constexpr float RayReach = 100;

        dx::UFunction* addPoints = nullptr;

        template <typename T>
        T* field(dx::UObject* object, const char* name, int index = 0)
        {
            return object ? reinterpret_cast<T*>(object->propertyAddress(dx::Name(name), index)) : nullptr;
        }

        dx::UObject* flagsOf(dx::UObject* player)
        {
            dx::UObject** flags = field<dx::UObject*>(player, "FlagBase");
            return flags && *flags && !(*flags)->destroyed ? *flags : nullptr;
        }

        int readFlag(dx::UObject* flags, const std::string& name)
        {
            dx::vm::Call call(flags, dx::Name("GetInt"));
            call.n(dx::Name(name)).run();
            return *reinterpret_cast<const int32_t*>(call.returnValue());
        }

        // The game drops it when the next mission begins.
        void writeFlag(dx::UObject* flags, const std::string& name, int value, int mission)
        {
            dx::vm::Call(flags, dx::Name("SetInt")).n(dx::Name(name)).i(value).b(true).i(mission + 1).run();
        }

        std::string placeFlag(std::string_view map, std::string_view actor)
        {
            return "VRT_" + std::string(map) + "_" + std::string(actor);
        }

        std::string talkFlag(std::string_view conversation)
        {
            return "VRT_Talk_" + std::string(conversation);
        }

        std::string countFlag(std::string_view map, int type)
        {
            return "VRT_" + std::string(map) + "_Found" + std::to_string(type);
        }

        dx::UObject* levelInfo(const dx::World& world)
        {
            dx::UClass* cls = dx::objects::findClass("DeusEx.DeusExLevelInfo");
            for (dx::UObject* actor : world.actors) {
                if (actor && !actor->destroyed && actor->data && cls && actor->cls->isChildOf(cls)) {
                    return actor;
                }
            }
            return nullptr;
        }

        const LevelItems* findLevel(const std::string& map)
        {
            const auto it = std::find_if(std::begin(vrtracker::Levels), std::end(vrtracker::Levels), [&](const LevelItems& level) { return dx::iequals(level.map, map); });
            return it != std::end(vrtracker::Levels) ? it : nullptr;
        }

        // Every award in the game goes through here. The caller tells which one it was.
        void onAddPoints(dx::UObject* player, dx::Frame& stack, void*)
        {
            const int32_t points = dx::vm::get<int32_t>(stack);
            dx::vm::finish(stack);
            dx::UObject* giver = stack.object;
            const uint32_t flags = addPoints->functionFlags;
            addPoints->functionFlags &= ~static_cast<uint32_t>(dx::FUNC_Native);
            dx::vm::Call(player, addPoints).i(points).run();
            addPoints->functionFlags = flags;

            dx::UObject* notes = flagsOf(player);
            dx::UClass* trigger = dx::objects::findClass("DeusEx.SkillAwardTrigger");
            dx::UClass* talk = dx::objects::findClass("DeusEx.ConPlayBase");
            if (!notes || !giver || !dx::World::current) {
                return;
            }
            dx::UObject* info = levelInfo(*dx::World::current);
            const LevelItems* level = info ? findLevel(dx::deusexlevelinfo::MapName(info)) : nullptr;
            if (!level) {
                return;
            }
            std::string flag;
            if (trigger && giver->isA(trigger)) {
                flag = placeFlag(level->map, giver->name.str());
            } else if (talk && giver->isA(talk)) {
                dx::UObject** con = field<dx::UObject*>(giver, "con");
                if (con && *con) {
                    flag = talkFlag(dx::conversation::conName(*con).str());
                }
            }
            if (!flag.empty()) {
                writeFlag(notes, flag, readFlag(notes, flag) + points, std::atoi(std::string(level->map).c_str()));
            }
            SDL_Log("DeusExXR_VR: %d points from %s, noted as %s", points, giver->name.c_str(), flag.empty() ? "nothing" : flag.c_str());
        }

        std::string videoSection()
        {
            return dx::config::system().get("Engine.Engine", "ViewportManager").value_or("WinDrv.WindowsClient");
        }

        bool upgrade(const dx::UClass* cls)
        {
            for (const char* name : { "DeusEx.AugmentationCannister", "DeusEx.AugmentationUpgradeCannister", "DeusEx.WeaponMod" }) {
                const dx::UClass* parent = dx::objects::findClass(name);
                if (parent && cls->isChildOf(parent)) {
                    return true;
                }
            }
            return false;
        }

        // Things to use up: ammunition, armour, medkits, tools, food.
        bool supply(const dx::UClass* cls)
        {
            const dx::UClass* pickup = dx::objects::findClass("Engine.Pickup");
            if (!pickup || !cls->isChildOf(pickup) || upgrade(cls)) {
                return false;
            }
            for (const char* name : { "DeusEx.NanoKey", "DeusEx.NanoKeyRing", "DeusEx.Credits", "DeusEx.Binoculars", "DeusEx.POVCorpse" }) {
                const dx::UClass* other = dx::objects::findClass(name);
                if (other && cls->isChildOf(other)) {
                    return false;
                }
            }
            return true;
        }

        std::string itemName(dx::UObject* object)
        {
            const std::string* name = field<std::string>(object, "ItemName");
            return name ? *name : std::string();
        }
    }

    void watchAwards()
    {
        dx::UClass* player = dx::objects::findClass("DeusEx.DeusExPlayer");
        dx::UFunction* function = player ? player->findFunction(dx::Name("SkillPointsAdd")) : nullptr;
        if (function && !addPoints) {
            addPoints = function;
            function->functionFlags |= dx::FUNC_Native;
            function->native = &onAddPoints;
        }
    }

    void Tracker::forget()
    {
        scannedAt = -1;
        known = false;
        left.clear();
    }

    void Tracker::update(dx::World& world, dx::UObject* player, float metre)
    {
        readChoices();
        const double now = world.timeSeconds;
        if (scannedAt >= 0 && now >= scannedAt && now < scannedAt + 0.3) {
            return;
        }
        // While the game is paused the clock stands still, and so does everything that is counted here.
        scannedAt = now;
        left.clear();
        known = false;
        dx::UObject* info = levelInfo(world);
        dx::UObject* flags = flagsOf(player);
        const LevelItems* level = info ? findLevel(dx::deusexlevelinfo::MapName(info)) : nullptr;
        if (!level || !flags) {
            return;
        }
        known = true;
        if (map != level->map) {
            map = level->map;
            tracked.clear();
        }
        title = dx::deusexlevelinfo::MissionLocation(info);
        const std::string_view mission = level->map.substr(0, 3);
        const int missionNumber = std::atoi(map.c_str());

        dx::UClass* award = dx::objects::findClass("DeusEx.SkillAwardTrigger");
        dx::UClass* cube = dx::objects::findClass("DeusEx.DataCube");
        dx::UClass* key = dx::objects::findClass("DeusEx.NanoKey");
        dx::UClass* box = dx::objects::findClass("DeusEx.Containers");
        dx::UClass* weapon = dx::objects::findClass("Engine.Weapon");
        // One of each kind of weapon that lies here, the nearest.
        const dx::Vector body = dx::actor::Location(player);
        std::set<std::string> carried;
        std::map<std::string, Left> weapons;
        auto offer = [&](const dx::UClass* kind, dx::UObject* actor) {
            const std::string name = kind->name.str();
            const dx::Vector place = dx::actor::Location(actor);
            const auto it = weapons.find(name);
            if (it == weapons.end() || (place - body).sizeSquared() < (it->second.place - body).sizeSquared()) {
                weapons[name] = { Weapons, itemName(kind->defaultObject), 0, actor, place, name };
            }
        };
        int most = 256;
        for (dx::UObject* item = dx::actor::Inventory(player); weapon && item && !item->destroyed && most > 0; item = dx::actor::Inventory(item), most--) {
            if (item->cls->isChildOf(weapon)) {
                carried.insert(item->cls->name.str());
            }
        }
        std::unordered_map<std::string, dx::UObject*> awards;
        std::vector<dx::UObject*> speakers;
        auto leave = [&](Type type, std::string name, dx::UObject* actor) {
            left.push_back({ type, std::move(name), 0, actor, dx::actor::Location(actor), actor->name.str() });
        };
        const float reach = SupplyReach * metre;
        auto close = [&](const dx::Vector& place) { return (place - body).sizeSquared() <= reach * reach; };
        auto nearby = [&](dx::UObject* actor) { return close(dx::actor::Location(actor)) || (!tracked.empty() && tracked.contains(actor->name.str())); };
        for (dx::UObject* actor : world.actors) {
            if (!actor || actor->destroyed || !actor->data) {
                continue;
            }
            const dx::UClass* cls = actor->cls;
            if (award && cls->isChildOf(award)) {
                awards.emplace(actor->name.str(), actor);
            } else if (key && cls->isChildOf(key)) {
                if (!dx::actor::Owner(actor)) {
                    const std::string* what = field<std::string>(actor, "Description");
                    leave(Nanokeys, what && !what->empty() ? *what : itemName(actor), actor);
                }
            } else if (cube && cls->isChildOf(cube)) {
                const dx::Name* tag = field<dx::Name>(actor, "textTag");
                const uint32_t* noted = field<uint32_t>(actor, "bAddToVault");
                if (tag && *tag != dx::Name() && noted && *noted) {
                    dx::vm::Call note(player, dx::Name("GetNote"));
                    note.n(*tag).run();
                    if (!*reinterpret_cast<dx::UObject**>(note.returnValue())) {
                        leave(DataCubes, itemName(actor), actor);
                    }
                }
            } else if (weapon && cls->isChildOf(weapon)) {
                if (!dx::actor::Owner(actor)) {
                    offer(cls, actor);
                }
            } else if (box && cls->isChildOf(box)) {
                dx::UObject** first = field<dx::UObject*>(actor, "contents");
                dx::UClass* content = first ? dx::cast<dx::UClass>(*first) : nullptr;
                if (content && nearby(actor) && supply(content)) {
                    leave(Supplies, itemName(content->defaultObject), actor);
                }
                for (const char* slot : { "contents", "content2", "content3" }) {
                    dx::UObject** held = field<dx::UObject*>(actor, slot);
                    dx::UClass* inside = held ? dx::cast<dx::UClass>(*held) : nullptr;
                    if (inside && upgrade(inside)) {
                        leave(Upgrades, itemName(inside->defaultObject), actor);
                    } else if (inside && key && inside->isChildOf(key)) {
                        leave(Nanokeys, itemName(inside->defaultObject), actor);
                    } else if (inside && weapon && inside->isChildOf(weapon)) {
                        offer(inside, actor);
                    }
                }
            } else if (upgrade(cls)) {
                if (!dx::actor::Owner(actor)) {
                    leave(Upgrades, itemName(actor), actor);
                }
            } else if (nearby(actor) && supply(cls)) {
                if (!dx::actor::Owner(actor)) {
                    leave(Supplies, itemName(actor), actor);
                }
            } else if (dx::isPawn(actor) && actor != player) {
                speakers.push_back(actor);
            }
        }

        found.fill(0);
        total.fill(0);
        points = 0;
        allPoints = 0;
        for (const LevelItems& other : vrtracker::Levels) {
            if (other.map.substr(0, 3) != mission) {
                continue;
            }
            const std::array<int, TypeCount> held { 0, other.upgrades, other.dataCubes, other.nanokeys, 0 };
            for (size_t type = Upgrades; type <= Nanokeys; type++) {
                const std::string name = countFlag(other.map, static_cast<int>(type));
                int count = readFlag(flags, name);
                if (&other == level) {
                    const int here = static_cast<int>(std::count_if(left.begin(), left.end(), [&](const Left& one) { return one.type == static_cast<Type>(type); }));
                    // Something that the player drops here again still counts as found.
                    if (held[type] - here > count) {
                        count = held[type] - here;
                        writeFlag(flags, name, count, missionNumber);
                    }
                }
                found[type] += count;
                total[type] += held[type];
            }
        }
        // Whatever is not carried now is shown, also what the player dropped.
        std::set<std::string> kinds;
        for (const WeaponPlace& place : vrtracker::WeaponPlaces) {
            if (place.map.substr(0, 3) == mission) {
                kinds.insert(std::string(place.kind));
            }
        }
        for (const auto& [kind, one] : weapons) {
            kinds.insert(kind);
        }
        for (const std::string& kind : kinds) {
            total[Weapons]++;
            if (carried.contains(kind)) {
                found[Weapons]++;
            } else if (const auto it = weapons.find(kind); it != weapons.end()) {
                left.push_back(it->second);
            }
        }
        found[Supplies] = static_cast<int>(std::count_if(left.begin(), left.end(), [&](const Left& one) { return one.type == Supplies && close(one.place); }));
        auto addAward = [&](int worth, int given) {
            total[Experience]++;
            found[Experience] += given > 0 ? 1 : 0;
            points += given;
            allPoints += given > 0 ? given : worth;
        };
        for (const AwardPlace& place : vrtracker::AwardPlaces) {
            if (place.map.substr(0, 3) != mission) {
                continue;
            }
            const std::string name = placeFlag(place.map, place.actor);
            int given = readFlag(flags, name);
            if (place.map == level->map && given == 0) {
                const auto it = awards.find(std::string(place.actor));
                dx::UObject* actor = it != awards.end() ? it->second : nullptr;
                // Used places stop colliding, also in games saved before there was a tracker.
                if (!place.byEvent && actor && !dx::actor::bCollideActors(actor)) {
                    given = place.points;
                    writeFlag(flags, name, given, missionNumber);
                } else if (place.byEvent || !actor) {
                    left.push_back({ Experience, std::string(place.label), place.points, nullptr, {}, std::string(place.actor) });
                } else {
                    left.push_back({ Experience, std::string(place.label), place.points, actor, dx::actor::Location(actor), std::string(place.actor) });
                }
            }
            addAward(place.points, given);
        }
        for (const AwardTalk& talk : vrtracker::AwardTalks) {
            if (talk.mission != missionNumber) {
                continue;
            }
            const int given = readFlag(flags, talkFlag(talk.conversation));
            addAward(talk.points, given);
            if (given > 0) {
                continue;
            }
            const auto it = std::find_if(speakers.begin(), speakers.end(), [&](dx::UObject* pawn) { return dx::iequals(dx::actor::BindName(pawn), talk.owner); });
            if (it != speakers.end()) {
                left.push_back({ Experience, "Conversation", talk.points, *it, dx::actor::Location(*it), std::string(talk.conversation) });
            }
        }
    }

    std::string Tracker::check() const
    {
        const LevelItems* level = findLevel(map);
        if (!known || !level) {
            return "not known";
        }
        std::string text = map;
        const auto weapons = std::count_if(std::begin(vrtracker::WeaponPlaces), std::end(vrtracker::WeaponPlaces), [&](const WeaponPlace& place) { return place.map == level->map; });
        const std::array<int, TypeCount> held { 0, level->upgrades, level->dataCubes, level->nanokeys, static_cast<int>(weapons), 0 };
        for (size_t type = Upgrades; type < Supplies; type++) {
            const auto here = std::count_if(left.begin(), left.end(), [&](const Left& one) { return one.type == static_cast<Type>(type); });
            text += " " + std::to_string(here) + "/" + std::to_string(held[type]);
        }
        int lost = 0;
        for (const Left& one : left) {
            const auto place = std::find_if(std::begin(vrtracker::AwardPlaces), std::end(vrtracker::AwardPlaces), [&](const AwardPlace& award) { return award.map == level->map && award.actor == one.key; });
            lost += one.type == Experience && !one.actor && (place == std::end(vrtracker::AwardPlaces) || !place->byEvent) ? 1 : 0;
        }
        text += " missing " + std::to_string(lost) + " found " + std::to_string(found[Experience]);
        for (const WeaponPlace& place : vrtracker::WeaponPlaces) {
            if (place.map == level->map && std::none_of(left.begin(), left.end(), [&](const Left& one) { return one.type == Weapons && one.key == place.kind; })) {
                text += ", no " + std::string(place.kind);
            }
        }
        return text;
    }

    std::vector<const Tracker::Left*> Tracker::listed(const dx::Vector& body) const
    {
        std::vector<const Left*> list;
        for (const Left& one : left) {
            if (one.type == shown) {
                list.push_back(&one);
            }
        }
        // Those without a place come last.
        std::stable_sort(list.begin(), list.end(), [&](const Left* a, const Left* b) {
            if (!a->actor || !b->actor) {
                return a->actor && !b->actor;
            }
            return (a->place - body).sizeSquared() < (b->place - body).sizeSquared();
        });
        return list;
    }

    vrtracker::Page Tracker::page(const dx::Vector& body, float metre) const
    {
        static constexpr std::array<const char*, TypeCount> names { "Experience", "Upgrades", "Data cubes", "Nanokeys", "Weapon types", "Supplies" };
        vrtracker::Page page;
        page.choice = choice;
        page.shown = shown;
        if (!known) {
            page.place = "Not a level of the original game";
            return page;
        }
        page.place = title;
        page.summary = std::to_string(points) + " of " + std::to_string(allPoints) + " points";
        for (size_t type = 0; type < TypeCount; type++) {
            page.groups.push_back({ names[type], found[type], type == Supplies ? -1 : total[type], (types & (1 << static_cast<int>(type))) != 0 });
        }
        const std::vector<const Left*> list = listed(body);
        page.listed = list.empty() ? std::string(names[shown]) + ": nothing left here" : std::string(names[shown]) + " left here";
        if (shown == Supplies) {
            page.listed = list.empty() ? "No supplies within 25 m" : "Supplies within 25 m";
        }
        const int elsewhere = total[shown] - found[shown] - static_cast<int>(list.size());
        page.elsewhere = elsewhere > 0 ? std::to_string(elsewhere) + " elsewhere" : std::string();
        page.count = static_cast<int>(list.size());
        page.first = std::clamp(firstShown, 0, std::max(page.count - vrtracker::PageEntries, 0));
        for (int i = page.first; i < std::min(page.count, page.first + vrtracker::PageEntries); i++) {
            const Left* one = list[static_cast<size_t>(i)];
            const std::string distance = one->actor ? std::to_string(static_cast<int>(std::lround((one->place - body).size() / metre))) + " m" : std::string();
            page.entries.push_back({ one->name, one->points > 0 ? std::to_string(one->points) + " points" : std::string(), distance, tracked.contains(one->key) });
        }
        return page;
    }

    std::vector<vrtracker::Ray> Tracker::rays(const dx::Vector& body, float metre) const
    {
        // Blue, gold, green, purple, red and white.
        static constexpr std::array<dx::Vector, TypeCount> colours { { { 0.35f, 0.8f, 2.0f }, { 1.5f, 1.0f, 0.15f }, { 0.3f, 1.5f, 0.4f }, { 1.2f, 0.4f, 2.0f }, { 2.0f, 0.3f, 0.25f }, { 1, 1, 1 } } };
        constexpr int nearest = 1;
        constexpr int chosen = 3;
        std::vector<vrtracker::Ray> rays;
        if (!known || choice == 0) {
            return rays;
        }
        auto add = [&](std::vector<vrtracker::Ray>& to, const Left& one) {
            vrtracker::Ray ray;
            ray.target = one.actor;
            ray.end = one.place;
            ray.colour = colours[one.type];
            to.push_back(ray);
        };
        auto within = [&](const Left& one, float reach) { return (one.place - body).sizeSquared() <= reach * reach * metre * metre; };
        auto closer = [&](const vrtracker::Ray& a, const vrtracker::Ray& b) { return (a.end - body).sizeSquared() < (b.end - body).sizeSquared(); };
        for (const Left& one : left) {
            const bool wanted = choice == chosen ? tracked.contains(one.key) : one.type != Supplies && (types & (1 << one.type)) != 0 && within(one, RayReach);
            if (one.actor && wanted) {
                add(rays, one);
            }
        }
        std::stable_sort(rays.begin(), rays.end(), closer);
        // A crate can hold two things that are looked for.
        rays.erase(std::unique(rays.begin(), rays.end(), [](const auto& a, const auto& b) { return a.target == b.target; }), rays.end());
        constexpr size_t crowd = 20;
        const size_t most = choice == chosen ? crowd : choice == nearest ? 1 : 3;
        rays.resize(std::min(rays.size(), most));
        // All supplies nearby, besides whatever else is pointed at.
        std::vector<vrtracker::Ray> supplies;
        for (const Left& one : left) {
            if (one.type == Supplies && (types & (1 << Supplies)) != 0 && within(one, SupplyReach)
                && std::none_of(rays.begin(), rays.end(), [&](const vrtracker::Ray& ray) { return ray.target == one.actor; })) {
                add(supplies, one);
            }
        }
        std::stable_sort(supplies.begin(), supplies.end(), closer);
        supplies.resize(std::min(supplies.size(), crowd - rays.size()));
        rays.insert(rays.end(), supplies.begin(), supplies.end());
        return rays;
    }

    bool Tracker::press(const vrtracker::Spot& spot, const dx::Vector& body)
    {
        if (!known) {
            return false;
        }
        switch (spot.kind) {
        case vrtracker::Spot::Choice:
            choice = spot.index;
            break;
        case vrtracker::Spot::Box:
            types ^= 1 << spot.index;
            break;
        case vrtracker::Spot::Group:
            shown = static_cast<Type>(spot.index);
            firstShown = 0;
            break;
        case vrtracker::Spot::Entry: {
            const std::vector<const Left*> list = listed(body);
            // Without a place there is nothing to point at.
            if (spot.index >= static_cast<int>(list.size()) || !list[static_cast<size_t>(spot.index)]->actor) {
                return false;
            }
            const std::string& key = list[static_cast<size_t>(spot.index)]->key;
            if (!tracked.erase(key)) {
                tracked.insert(key);
                choice = 3;
            }
            break;
        }
        case vrtracker::Spot::Bar:
        case vrtracker::Spot::Nothing:
            return false;
        }
        keepChoices();
        return true;
    }

    void Tracker::readChoices()
    {
        if (choicesRead) {
            return;
        }
        choicesRead = true;
        const dx::Ini& ini = dx::config::system();
        choice = std::clamp(std::atoi(ini.get(videoSection(), RaysKey).value_or("0").c_str()), 0, 3);
        types = std::atoi(ini.get(videoSection(), TypesKey).value_or("1").c_str());
    }

    void Tracker::keepChoices() const
    {
        dx::Ini& ini = dx::config::system();
        ini.set(videoSection(), RaysKey, std::to_string(choice));
        ini.set(videoSection(), TypesKey, std::to_string(types));
        ini.save();
    }

    std::string bodyContents(dx::UObject* carcass)
    {
        dx::UClass* money = dx::objects::findClass("DeusEx.Credits");
        dx::UClass* ammo = dx::objects::findClass("Engine.Ammo");
        bool credits = false;
        bool items = false;
        int most = 64;
        for (dx::UObject* item = dx::actor::Inventory(carcass); item && !item->destroyed && most > 0; item = dx::actor::Inventory(item), most--) {
            if (money && item->cls->isChildOf(money)) {
                credits = true;
            } else if (!ammo || !item->cls->isChildOf(ammo)) {
                // Loose ammunition cannot be taken from a body.
                items = true;
            }
        }
        return credits ? items ? "Credits, items" : "Credits" : items ? "Items" : "Empty";
    }
}
