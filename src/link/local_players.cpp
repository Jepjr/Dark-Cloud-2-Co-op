// local_players.cpp: local_players.hpp. Jep, 2026-12-28.
#include "coop/link/local_players.hpp"

#include <chrono>
#include <cstdlib>
#include <optional>
#include <string>
#include <thread>

#include "coop/core/player_types.hpp"
#include "coop/link/join_ask.hpp"
#include "coop/link/link.hpp"
#include "coop/lobby/internet.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/local_seats.hpp"
#include "coop/lobby/room.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/roster.hpp"
#include "coop/split/local_play.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"
#include "coop/view/view.hpp"

namespace coop::link {

namespace {

// How this pane's game is started once more should it end by itself (present split_window.cpp): the game it is in, and the hero it plays now.
void SayAgain() {
    const split::Pane              &pane = split::ThisPane();
    const std::optional<PlayerNo>   own = pane.ring != nullptr ? ViewPlayer() : std::nullopt;
    const std::optional<Character>  plays = own ? roster::CharacterOf(*own) : std::nullopt;
    if (const split::AgainWords words = plays ? lobby::AgainAs(plays->number()) : split::AgainWords{}; !words.join.empty() && !(pane.ring->Again(pane.view) == words)) {
        pane.ring->SayAgain(pane.view, words);
    }
}

// Its lobby shows it where this copy's player sat down (view lobby_screen.cpp): the way to the host has none yet.
void SayWay(bool seated, std::chrono::steady_clock::time_point asked) {
    const split::Pane &pane = split::ThisPane();
    const bool         none = lobby::NoWayYet(seated, lobby::Join().by == session::JoinBy::kCode && lobby::Internet().own_code.empty(), std::chrono::steady_clock::now() - asked);
    if (pane.ring != nullptr && pane.ring->NoWay(pane.view) != none) {
        lobby::SessionLine(none ? "local: no way to the host yet, it goes on trying" : "local: in the host's lobby");
        pane.ring->SayNoWay(pane.view, none);
    }
}

} // namespace

void LocalPlayersFrame() {
    lobby::LocalSeatsFrame();
    SetSecondPortKept(split::PadHeld("port 2"));
    if (InPlay()) { // (a split screen's window is one picture till every half can say it: split EveryPanePlays)
        split::SayIPlay(true);
        SayAgain();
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
    const auto asked = std::chrono::steady_clock::now();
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
        SayWay(seat != 0, asked);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    SayWay(true, asked);
    split::SayMyPlayer(PlayerNo::FromNumber(seat));
    TakeOffer(loop_no, arg); // (given up: the title, as any joiner's)
    return true;
}

} // namespace coop::link
