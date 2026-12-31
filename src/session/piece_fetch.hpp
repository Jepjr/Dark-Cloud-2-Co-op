#pragma once
// piece_fetch.hpp: an arriver's fetch of an offer's bytes (offer.hpp): the pieces asked for, taken and put together. Jep, 2026-12-30.
// On the Endpoint's reader thread (transport Taker): a piece's bytes copied as it comes, and the next pieces asked for with it, so the window grows with
// the link's round trip. Asked once a frame of the game, and before that frame read the answers, a round took two frames: six or seven rounds for a town's
// 4 to 7 MB, some 400 ms on one PC, whose round trip is far under one. DC1 sends its pieces from a thread of their own (netplay_pieces.cpp PieceSendThread).
// The game thread asks each frame too (Ask): what is overdue again, and over a far link all of it, a round at a time (AskPace).
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/session/ask_pace.hpp"
#include "coop/transport/socket.hpp"

namespace coop::session {

enum class OfferWhat : std::uint8_t;

class PieceFetch {
public:
    // `pace`: the one the asks before these went by (its window is kept from one fetch to the next, as DC1's: netplay_pieces.cpp:11).
    // `behind`: one from the same copy whose pieces were all asked for (AllAsked) and still come: these go on the same line at its pace, the two as one fetch
    // (DC1 coop-resendrtt, netplay_internal.hpp:396: the next part goes once the last one's pieces all went, and one window counts them all).
    PieceFetch(transport::Endpoint &endpoint, PlayerNo own, PlayerNo server, std::uint32_t number, OfferWhat what, std::size_t bytes, bool far, const AskPace &pace,
               const PieceFetch *behind = nullptr);
    ~PieceFetch();
    PieceFetch(const PieceFetch &) = delete;
    PieceFetch &operator=(const PieceFetch &) = delete;

    void Ask(long long now);                        // the game thread's, each frame
    bool Heard(const transport::Received &received); // the reader thread's (or a pump's, of one queued before): whether it is a piece of these, so nobody else's
    bool Whole() const {
        return left_.load() == 0;
    }
    bool AllAsked() const; // each piece once
    const std::vector<unsigned char> &bytes() const { // (whole: written no more)
        return bytes_;
    }
    long long HeardMs() const { // its last piece (-1: none)
        return heard_ms_.load();
    }
    struct Counts {
        long long asks = 0, pieces = 0, again = 0;
        long long whole_ms = -1; // when its last piece came
    };
    Counts  counts() const;
    AskPace pace() const;
    void    OnLine(const std::function<void(AskPace &)> &asks) const; // what else goes on its line meanwhile, by its pace

private:
    struct Line { // what the fetches on it share
        std::mutex  lock;
        AskPace     pace;
        std::size_t unasked = 0; // their pieces never asked for
    };
    void Send(std::size_t piece, long long now); // (under the line's lock)

    transport::Endpoint        &endpoint_;
    const PlayerNo              own_, server_;
    const std::uint32_t         number_;
    const OfferWhat             what_;
    const bool                  far_;
    const std::shared_ptr<Line> line_; // its lock: over all below but the atomics (taken before the Endpoint's)
    std::vector<unsigned char>  bytes_;
    std::vector<long long>      asked_ms_;    // -1: never asked; kHave: here
    std::vector<bool>           again_;       // asked more than once (its answer no latency sample)
    std::size_t                 next_ = 0;    // the first never asked
    std::size_t                 unasked_;     // of the line's, these
    int                         out_ = 0;     // asks not answered, nor overdue as the game thread last looked
    long long                   first_ms_ = -1; // its first ask (its pace's silence before any answer)
    Counts                      counts_;
    std::atomic<std::size_t>    left_;
    std::atomic<long long>      heard_ms_{-1};
    static constexpr long long  kHave = -2;
};

} // namespace coop::session
