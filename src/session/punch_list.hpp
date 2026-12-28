// punch_list.hpp: the addresses a host's router is opened towards, for friends it has no link with yet (pane-router). Jep, 2026-12-28. DC1's
// NatLater (netplay_title.cpp NatLaterTick): each code heard, a Steam friend's or that of a further player at a joining PC (DCO-4231: that copy's
// port is its own, and a router lets in only those written to), is punched towards every 250 ms for a minute since it was last heard.
// Game-free: src\link\outside_door.cpp drives it. Selftest guest-seats.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

#include "coop/core/max_players.hpp"
#include "coop/transport/socket.hpp"

namespace coop::session {

class PunchList {
public:
    static constexpr long long   kEveryMs = 250;
    static constexpr long long   kHeardMs = 60000;
    static constexpr std::size_t kMost = 4u * kMaxPlayers; // (a friend's code changes as they host anew)

    // An address heard now. True: new here, and punched towards at the next look.
    bool Heard(const transport::Address &at, long long now) {
        auto one = std::ranges::find_if(rows_, [&](const Row &row) { return row.at == at; });
        const bool fresh = one == rows_.end();
        if (fresh) { // (a free place, else the one longest unheard)
            one = std::ranges::min_element(rows_, {}, [](const Row &row) { return row.at ? row.heard_ms : -1; });
            one->at = at;
            next_ms_ = 0;
        }
        one->heard_ms = now;
        return fresh;
    }
    // Once a frame: `punch` called for each that is due.
    template <typename Punch>
    void Frame(long long now, Punch punch) {
        if (now < next_ms_) {
            return;
        }
        next_ms_ = now + kEveryMs;
        for (Row &row : rows_) {
            if (row.at && now - row.heard_ms >= kHeardMs) {
                row = Row{};
            } else if (row.at) {
                punch(*row.at);
            }
        }
    }

private:
    struct Row {
        std::optional<transport::Address> at;
        long long                         heard_ms = 0;
    };
    std::array<Row, kMost> rows_{};
    long long              next_ms_ = 0;
};

} // namespace coop::session
