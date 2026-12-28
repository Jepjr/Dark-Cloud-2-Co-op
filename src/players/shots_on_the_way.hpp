// shots_on_the_way.hpp: which of a player's own pictures a save made meanwhile still waits for (s9-loss-on-the-way). Jep, 2026-12-26.
// A shot is heard first, then its picture's head with a serial, then its parts; a picture its menu puts back into the album (act) has a head
// and parts and no shot. A save owes each by its serial, or, with no head here yet, the next shot's head: never the next picture whatever it is.
// Game-free: kept-file-selftest.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "coop/players/beside_save.hpp"

namespace coop::beside {

struct ShotsOnTheWay {
    struct Owed {
        int                        heads = 0;
        std::vector<std::uint64_t> serials;
    };
    int           shots = 0; // heard, their pictures' heads not here yet
    Owed          owed[kImages];
    std::uint64_t sent = 0; // the last this copy sent for its player (0: none), and whether it was its menu's
    bool          sent_act = false;

    void Head(std::uint64_t serial, bool act) {
        if (act || shots == 0) {
            return;
        }
        --shots;
        for (Owed &one : owed) {
            if (one.heads > 0) {
                --one.heads;
                one.serials.push_back(serial);
            }
        }
    }
    // The picture is all here (or refused): whether that image owes it.
    bool Came(std::uint64_t serial, std::size_t slot) {
        return std::erase(owed[slot].serials, serial) != 0;
    }
    bool Owes(std::size_t slot) const {
        return owed[slot].heads > 0 || !owed[slot].serials.empty();
    }
    // An image is built. coming: the picture whose parts come now, done: the last that came. unsent: so many shots this copy has not sent.
    // What of its own goes into the image now: the one sent, and so many of the unsent; the rest is owed.
    struct Now {
        bool sent = false;
        int  unsent = 0;
    };
    Now Image(std::size_t slot, std::uint64_t coming, std::uint64_t done, int unsent) {
        Now   now;
        Owed &one = owed[slot];
        one = {};
        one.heads = shots;
        if (coming != 0 && coming != sent) {
            one.serials.push_back(coming);
        }
        if (sent != 0 && sent != done) {
            const bool headless = sent != coming && !sent_act; // (a shot nobody's step has heard of yet is after this save)
            now.sent = !headless || one.heads > 0;
            one.heads -= headless && one.heads > 0 ? 1 : 0;
        }
        now.unsent = std::min(unsent, one.heads);
        one.heads -= now.unsent;
        return now;
    }
    void Over() { // the player is elsewhere, or another copy's state is put in: what was coming comes another way or not at all
        *this = {};
    }
};

} // namespace coop::beside
