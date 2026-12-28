// local_players.cpp: local_players.hpp. Jep, 2026-12-28.
#include "coop/link/local_players.hpp"

#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

#include "coop/core/player_types.hpp"
#include "coop/link/join_ask.hpp"
#include "coop/link/link.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/local_seats.hpp"
#include "coop/lobby/room.hpp"
#include "coop/players/pads.hpp"
#include "coop/split/local_play.hpp"
#include "coop/split/panes.hpp"
#include "coop/view/view.hpp"

namespace coop::link {

void LocalPlayersFrame() {
    lobby::LocalSeatsFrame();
    SetSecondPortKept(split::PadHeld("port 2"));
    if (InPlay()) { // (a split screen's window is one picture till every half can say it: split EveryPanePlays)
        split::SayIPlay(true);
    } else if (!Linked() && !Arriving()) {
        split::SayIPlay(false);
    }
}

bool HandedSeatStart(int *loop_no, INIT_LOOP_ARG *arg) {
    const char *join = std::getenv("DC2_LOCAL_JOIN"), *profile = std::getenv("DC2_LOCAL_PROFILE"), *hero = std::getenv("DC2_LOCAL_HERO");
    if (join == nullptr || profile == nullptr || hero == nullptr) {
        return false;
    }
    if (const char *language = std::getenv("DC2_LOCAL_LANGUAGE"); language != nullptr) {
        PlayInLanguage(std::atoi(language)); // (the title would have asked it)
    }
    lobby::SessionLine("local: this copy is " + std::string(profile) + "'s, a player of a split screen: it goes straight to that lobby");
    lobby::AskJoin(std::getenv("DC2_LOCAL_CODE") != nullptr ? session::JoinBy::kCode : session::JoinBy::kAddress, join, false);
    const session::LobbySay mine{.profile = profile, .new_profile = false, .hero = std::atoi(hero), .ready = true};
    int seat = 0;
    while (!Arriving()) {
        PumpAtBoot(); // (its window's end ends it here too)
        JoinAskFrame();
        const lobby::JoinStage stage = lobby::Join().stage;
        const bool             seated = lobby::Room().role == lobby::RoomRole::kJoiner;
        if ((stage != lobby::JoinStage::kAsking && stage != lobby::JoinStage::kSame) || (seat != 0 && !seated && !Arriving())) {
            lobby::SessionLine("local: no seat in the host's lobby: " + lobby::Join().words);
            std::exit(3); // (the host's copy sees it end, and says so)
        }
        if (seated && !lobby::Room().mine.ready) {
            lobby::SetMine(mine);
        }
        JoinerTalkFrame();
        seat = lobby::Room().room.yours != 0 ? lobby::Room().room.yours : seat;
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    split::SayMyPlayer(PlayerNo::FromNumber(seat));
    TakeOffer(loop_no, arg); // (given up: the title, as any joiner's)
    return true;
}

} // namespace coop::link
