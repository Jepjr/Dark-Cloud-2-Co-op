// punch_list.hpp: the addresses a host's router is opened towards, for friends it has no link with yet (pane-router). Jep, 2026-12-28. DC1's
// NatLater (netplay_title.cpp NatLaterTick): each code heard, a Steam friend's or that of a further player at a joining PC (DCO-4231: that copy's
// port is its own, and a router lets in only those written to), is punched towards every 250 ms for a minute since it was last heard.
// Game-free: src\link\outside_door.cpp drives it. Selftest guest-seats.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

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

// The friend whose code the host typed: written to until that friend is in, whoever else is. Of the copies linked now (`links`) it is the one at the
// code's address; or one that came since the code was typed from the same internet address (a router may give each way another port), or, where the
// code holds this PC's own internet address, from inside this home.
class TypedFriend {
public:
    void Typed(const transport::Address &at, long long now, const std::vector<transport::Address> &links) {
        at_ = at;
        since_ms_ = now;
        next_ms_ = 0;
        before_ = links;
        answered_ = false;
        in_.reset();
    }
    // Once a frame. True: it is written to now. `last`: whom the last datagram came from.
    bool Frame(long long now, const std::vector<transport::Address> &links, const transport::Address &last, const std::optional<transport::Address> &outside) {
        std::erase_if(before_, [&](const transport::Address &one) { return std::ranges::find(links, one) == links.end(); });
        const auto it = std::ranges::find_if(links, [&](const transport::Address &one) { return Its(one, outside); });
        in_ = it != links.end() ? std::optional<transport::Address>(*it) : std::nullopt;
        answered_ = answered_ || in_ || Its(last, outside);
        if (!at_ || in_ || now < next_ms_) {
            return false;
        }
        next_ms_ = now + PunchList::kEveryMs;
        return true;
    }
    const std::optional<transport::Address> &at() const { // whose code it is; nothing: none was typed
        return at_;
    }
    const std::optional<transport::Address> &in() const { // where it came in from
        return in_;
    }
    bool answered() const {
        return answered_;
    }
    long long since_ms() const {
        return since_ms_;
    }

private:
    bool Its(const transport::Address &one, const std::optional<transport::Address> &outside) const {
        if (!at_ || one == *at_) {
            return at_.has_value();
        }
        const bool here = outside && outside->ip == at_->ip && one.home();
        return (one.ip == at_->ip || here) && std::ranges::find(before_, one) == before_.end();
    }
    std::optional<transport::Address> at_, in_;
    long long                         since_ms_ = 0, next_ms_ = 0;
    std::vector<transport::Address>   before_; // who was linked as it was typed, and still is
    bool                              answered_ = false;
};

} // namespace coop::session
