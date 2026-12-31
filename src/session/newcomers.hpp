// newcomers.hpp: the friends who come into the session under way, as every copy of the group holds them (count-is-a-variable; s8-drop-in).
// Jep, 2026-12-28. The lobby is one copy's, and the group's leader may be another's: that copy says whom it seated as a command (SeatedCommand), so
// every copy knows of the friend on one frame, and whoever leads says its coming, builds its save and offers it. Before, the lobby's copy
// marked the friend for itself alone and only a leader offers: with another player leading nobody ever offered a third one anything.
// A friend's steps: kAsks, a lobby seated it and the group knows; kSaid, on the leader's copy, its coming said as an out that names its
// character (OutCommand::hero); kTaken, that out taken, on every copy: the leader's builds its save, and should that leader be gone before the
// friend stands anywhere, the next one does; kOffered, on the copy that built it.
// Link asks this class (link_newcomer.ipp), and so do the copies of session-selftest.cpp. Game-free.
#pragma once

#include <cstdint>
#include <optional>
#include <utility>

#include "coop/session/command.hpp"
#include "coop/session/members.hpp"

namespace coop::session {

enum class Coming : std::uint8_t { kNone, kAsks, kSaid, kTaken, kOffered };

class Newcomers {
public:
    // The lobby's copy says a seated friend again after this many frames until its coming is taken: a copy that came into the group since, or that
    // the lobby's player came to, has heard of none.
    static constexpr Tick kSaidAgain = 30;

    // `own`: this copy's players. `open`, of a session a lobby began: the seats nobody had taken then (none: no lobby seats anyone here).
    void Begin(wire::PlayerSet own, std::optional<wire::PlayerSet> open) {
        *this = {};
        own_ = own;
        lobby_ = open.has_value();
        unsaid_ = open.value_or(wire::PlayerSet());
    }

    Coming Of(PlayerNo player) const {
        return rows_[player.row()].step;
    }
    // Whether a first ask of it is no matter yet: its seat was free, or its last player went for good, and its lobby has yet to say who has it
    // (or this copy's has, its word not taken yet).
    bool Unsaid(PlayerNo player) const {
        return Of(player) == Coming::kNone && (unsaid_.Has(player) || rows_[player.row()].lobby);
    }
    // Whether it is seated and its coming not said yet, here or by its lobby.
    bool Waits(PlayerNo player) const {
        return rows_[player.row()].lobby.has_value() || Of(player) == Coming::kAsks;
    }

    // The lobby's copy: a friend it seated, and one of them, or of those at the start, who comes no more.
    void Seat(SeatedCommand who) {
        Row &row = rows_[who.player.row()];
        who.number = row.seated + 1;
        row = Row{.lobby = who, .seated = who.number};
    }
    // The lobby's copy: a player's new copy asks it for a seat, so the one in this group is over. Whoever leads takes that one out (link ArriverAgain).
    void Over(PlayerNo player) {
        rows_[player.row()].over = true;
    }
    void Unseat(PlayerNo player) {
        Row &row = rows_[player.row()];
        row = Row{.gone = true, .seated = row.seated};
    }
    // The lobby's copy, with its input for a frame (`in`: its group): one word at most, that somebody comes no more or whose copy is over first, then the friend longest unsaid.
    std::optional<Command> Say(Tick next, wire::PlayerSet in) {
        Row *due = nullptr;
        for (PlayerNo player : AllPlayers()) {
            Row &row = rows_[player.row()];
            if (std::exchange(row.gone, false) && !in.Has(player)) {
                return Make(OutCommand{player, OutWhy::kGaveUp}); // (refused, as it is not in, on one frame on every copy: Follow)
            }
            if (std::exchange(row.over, false) && in.Has(player)) {
                return Make(OverCommand{player});
            }
        }
        for (Row &row : rows_) {
            if (row.lobby && (row.said < 0 || next - row.said >= kSaidAgain) && (due == nullptr || row.said < due->said)) {
                due = &row;
            }
        }
        if (due == nullptr) {
            return std::nullopt;
        }
        due->said = next;
        return Make(*due->lobby);
    }

    // The leader's copy: one that is to come by a town as a friend does, though it sat in the lobby at the start (link ComesByTown).
    void ByTown(PlayerNo player) {
        rows_[player.row()].step = Coming::kAsks;
    }
    void Said(PlayerNo player) {
        rows_[player.row()].step = Coming::kSaid;
    }
    // Its save is this copy's to build now: its coming is taken, by an out of this copy's player, or of one gone since while this one's leads.
    bool Builds(PlayerNo player, std::optional<PlayerNo> leader) const {
        const Row &row = rows_[player.row()];
        const std::optional<PlayerNo> by = row.server ? row.server : leader;
        return row.step == Coming::kTaken && by && own_.Has(*by);
    }
    void Offered(PlayerNo player) {
        rows_[player.row()].step = Coming::kOffered;
    }
    void Done(PlayerNo player) {
        rows_[player.row()].step = Coming::kNone;
    }

    // Every copy, with each command as its frame is taken. Its answer: a friend this copy hears of for the first time.
    std::optional<SeatedCommand> Follow(const Outcome &outcome, Tick frame) {
        const bool taken = outcome.refusal == Refusal::kNone;
        if (const std::optional<InCommand> in = AsIn(outcome.command); in && taken) {
            unsaid_ = unsaid_.Without(wire::PlayerSet::Of(in->player)); // (a seating said beside it stands: it is out again by its coming, OutCommand::hero)
            if (in->newcomer) { // (it comes into the scene that runs, by its area's start: no town's save is built for it)
                Row &row = rows_[in->player.row()];
                row.step = Coming::kNone;
                row.lobby.reset();
                row.quiet = frame + kSaidAgain;
            }
        }
        if (const std::optional<SeatedCommand> who = AsSeated(outcome.command); who && taken) {
            Row &row = rows_[who->player.row()];
            if (frame < row.quiet || (row.number == who->number && row.seater == outcome.sender)) {
                return std::nullopt; // (said again)
            }
            row.number = who->number;
            row.seater = outcome.sender;
            row.step = Coming::kAsks;
            return who;
        }
        const std::optional<OutCommand> out = AsOut(outcome.command);
        if (!out) {
            return std::nullopt;
        }
        Row &row = rows_[out->player.row()];
        if (out->hero) {
            if (taken) {
                row.step = Coming::kTaken;
                row.server = outcome.sender;
                row.lobby.reset();
                row.quiet = frame + kSaidAgain; // (its lobby's word may be on its way still)
                unsaid_ = unsaid_.Without(wire::PlayerSet::Of(out->player));
            } else if (row.step == Coming::kSaid) {
                row.step = Coming::kAsks; // (who said it led no more by then)
            }
        } else if (out->why == OutWhy::kGaveUp && outcome.refusal == Refusal::kNotIn) {
            row.step = row.step == Coming::kAsks ? Coming::kNone : row.step;
        } else if (taken) {
            Went(*out);
        }
        return std::nullopt;
    }

    // This copy is a group of its own from here, cut off, or came back to one by a state: what it heard of others' friends is that group's.
    // Its own lobby's are its to say anew.
    void Elsewhere() {
        for (Row &row : rows_) {
            const bool own = row.lobby || (row.seater && own_.Has(*row.seater));
            row = own ? row : Row{.seated = row.seated};
            row.server.reset();
            row.said = -1;
        }
    }

private:
    struct Row {
        Coming                       step = Coming::kNone;
        std::optional<SeatedCommand> lobby = std::nullopt; // this copy's lobby seated it, its coming not taken yet
        bool                         gone = false; // ... or it comes no more, to be said
        bool                         over = false; // ... or its copy in this group is over, to be said
        Tick                         said = -1;    // the frame this copy last said it with
        std::uint32_t                seated = 0;   // the times this copy's lobby gave the seat
        std::uint32_t                number = 0;   // the seating this copy last heard of
        std::optional<PlayerNo>      seater = std::nullopt; // ... and whose copy's lobby said it
        std::optional<PlayerNo>      server = std::nullopt; // who led as its coming was taken; none: that one is gone
        Tick                         quiet = 0;    // till this frame a seating heard is the one just taken
    };

    // A player out of the group, or gone in the place where it is.
    void Went(const OutCommand &out) {
        const bool parted = out.why == OutWhy::kParted;
        if (!parted && out.why != OutWhy::kCatchUp) {
            Row &row = rows_[out.player.row()];
            row.step = row.step == Coming::kTaken ? Coming::kNone : row.step; // (it quit or died before it stood anywhere)
            unsaid_ = lobby_ ? unsaid_.With(wire::PlayerSet::Of(out.player)) : unsaid_;
        }
        for (Row &row : rows_) {
            if (own_.Has(out.player)) {
                break; // (this copy's own went: what it began it ends)
            }
            // The lobby's player went: its friend is said where that one is now.
            const bool asked = row.step == Coming::kAsks && row.seater == out.player && !row.lobby;
            // The leader who took one in: gone to another place, it serves it from there; gone for good, whoever leads next does.
            const bool served = row.step == Coming::kTaken && row.server == out.player;
            if (asked || (served && parted)) {
                row.step = Coming::kNone;
                row.number = 0;
            } else if (served) {
                row.server.reset();
            }
        }
    }

    Row             rows_[kMaxPlayers];
    wire::PlayerSet own_, unsaid_;
    bool            lobby_ = false;
};

} // namespace coop::session
