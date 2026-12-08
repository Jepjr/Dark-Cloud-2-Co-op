// records.cpp: the registry of co-op's records (records.hpp). Jep, 2026-12-08.
#include "coop/players/records.hpp"

#include <cstring>
#include <vector>

#include "coop/core/switches.hpp"

namespace coop {
namespace {

// CONST: the lines are the code's own, handed in at the copy's start in one fixed order and the same on every copy of a build
// (which records exist is the build's, never a fact of this copy).
struct Registry {
    std::vector<PlayerRecord> lines;
    std::vector<WholeRecord>  whole;
};
Registry g_registry;

template <class Record> void AddRecords(std::vector<Record> &to, const Record *lines, int count) {
    for (int i = 0; i < count; ++i) {
        bool have = false;
        for (const Record &line : to) {
            have = have || std::strcmp(line.name, lines[i].name) == 0;
        }
        if (!have) {
            to.push_back(lines[i]);
        }
    }
}

// Whether a line's record starts again with `lifetime`: its own, or a session's (every record is its session's at most).
bool StartsWith(Lifetime line, Lifetime lifetime) {
    return lifetime == Lifetime::kSession || line == lifetime;
}

} // namespace

void AddPlayerRecords(const PlayerRecord *lines, int count) {
    AddRecords(g_registry.lines, lines, count);
}

void AddWholeRecords(const WholeRecord *lines, int count) {
    AddRecords(g_registry.whole, lines, count);
}

int PlayerRecordCount() {
    return static_cast<int>(g_registry.lines.size());
}

void StartLifetime(Lifetime lifetime) {
    for (const PlayerRecord &line : g_registry.lines) {
        for (PlayerNo player : AllPlayers()) {
            if (StartsWith(line.lifetime, lifetime)) {
                line.reset(player);
            }
        }
    }
    for (const WholeRecord &line : g_registry.whole) {
        if (line.lifetime == Lifetime::kSession && SwitchOn(TestSwitch::kSessionKept)) { // the twin: nobody forgets them, as before
            continue;
        }
        if (StartsWith(line.lifetime, lifetime)) {
            line.reset();
        }
    }
}

void LeaveStep(PlayerNo player) {
    if (SwitchOn(TestSwitch::kLeaveKeeps)) { // the twin leave-keeps: the Roster says gone and nothing the player held is ended
        return;
    }
    for (const PlayerRecord &line : g_registry.lines) {
        if (line.leave != nullptr) {
            line.leave(player);
        }
        if (line.kept == nullptr) {
            line.reset(player);
        }
    }
}

void StatePutStep() {
    if (SwitchOn(TestSwitch::kOwnWordsKept)) { // the twin: a copy holds on to what it said in the world it left, as before
        return;
    }
    for (const PlayerRecord &line : g_registry.lines) {
        for (PlayerNo player : AllPlayers()) {
            if (line.put != nullptr) {
                line.put(player);
            }
        }
    }
    for (const WholeRecord &line : g_registry.whole) {
        if (line.put != nullptr) {
            line.put();
        }
    }
}

void EnterStep(PlayerNo player) {
    for (const PlayerRecord &line : g_registry.lines) {
        if (line.enter != nullptr) {
            line.enter(player);
        }
    }
}

} // namespace coop
