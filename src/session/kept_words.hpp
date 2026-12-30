// kept_words.hpp: the world's words this copy keeps until each player has them in (s9-words-kept). Jep, 2026-12-16.
// DC1's answer: coop_items_tell.cpp. Its g_known: what a copy has found or heard, each with the players who have it so (`has`); every
// copy keeps it, a join keeps it too (ItemsJoinTake), the group's leader tells who lacks it (TellAll), and a copy whose group
// lacks it puts it in by a command (Compare, QueuePut). Before, one copy alone kept a word and let it go at the answer, which
// says no more than that it was heard: a leader that dropped, or a hearer that dropped before it had it in, took it along.
//   - Kept: the group's finds by every copy of it (Found), and what another group told (Heard). Over a return the list stays
//     (Moved); an arriver takes its group's beside its own (Bytes, Take).
//   - Told (ToTell): by the copy that leads, to each player apart who has not said it is in, whoever found it; again after
//     kTellAgain frames when the channel owes that player nothing more (DC1: each half second).
//   - Given (ToGive) to a group that lacks it: at once by the word's own player's copy when that player is in the group, else the
//     leader's; by another's kNextGives frames later (DC1: a second a place), so one copy's leaving keeps none out.
//   - One look's words (FindWords: what one step changed) go in together, with the last of them (Arrives): two commands a frame bring them, and a save or
//     a link that drops in between had an item out of one bag and nowhere else, or in a bag and still on its way (s10-items-away). So they
//     are given only once all of them are here (Kept::whole), and those that came before the last are held on every copy of the group alike (WordsHad here).
//     DC1's give across places is one word (coop_worlds.cpp kWhatGive), so never half.
//   - Let go (LetGo): in here, and said to be in (HasThem) by every player apart. A player who dropped or left is not waited
//     for: it comes back by taking a group's whole world.
//   - A thing larger than one command (core world_word.hpp LargeThing; s9-photos-apart) is some hundreds of them, in a stream of their own:
//     told kLargeAhead past what is said to be in, given so many a frame as the caller has room for beside the plain words.
// This copy's own, read by no step: what it gives goes by commands, and what is in is the group's table (core words_had.hpp).
// Game-free: session-selftest.cpp, case `words`.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <utility>
#include <vector>

#include "coop/core/words_had.hpp"
#include "coop/session/command.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

// "These are in here": a stream's words through a number (wire::Kind::kWorldHad).
struct WordsMark {
    PlayerNo      player;
    std::uint32_t epoch = 1;
    std::uint32_t number = 1;
    friend bool   operator==(const WordsMark &, const WordsMark &) = default;
};
inline constexpr std::size_t kWordsMarkBytes = 1 + 4 + 4;
void                                  WriteWordsMark(wire::Writer &w, const WordsMark &mark);
std::optional<std::vector<WordsMark>> ReadWordsMarks(wire::Reader &r); // to the datagram's end, one at least

// Whom this copy's group tells its words: the players the group's own commands say are apart (WordsHad::apart, core apart.hpp: SHARED and carried, so a
// copy that arrived since knows them too), but its own and those who quit.
wire::PlayerSet ApartOf(const WordsHad &had, wire::PlayerSet own, wire::PlayerSet quit);

// Whether the player comes to this group by a meeting: apart from it, or in by an In that found it so (Apart::kComing) while its copy does
// not stand with the group yet (at: the frame that copy said it is at; from: the first its own input counts at). Asked of the table every
// copy of the group holds alike, so whichever copy leads by then knows it.
bool ComesByMeeting(const WordsHad &had, PlayerNo player, bool in, Tick from, std::optional<Tick> at);

class KeptWords {
public:
    static constexpr Tick        kTellAgain = 150;  // about five seconds: the channel itself says a lost one again at once
    static constexpr Tick        kGiveAgain = 60;   // a command given and not in by then is given again
    static constexpr Tick        kNextGives = 60;  // how much later each copy that is not the first to give does
    static constexpr std::size_t kMost = 8192;      // commands kept at most (some 600 KB; over half an hour of a fight's, unanswered)
    static constexpr std::size_t kMostLarge = 32768; // ... and of things larger than one, counted by themselves (some 150 pictures)
    // ... and heard (Heard): LetGo runs as a frame is taken, so a copy that stands would hold all that comes meanwhile. Past it a word is not
    // kept, nor said to be in, so it is told again. Honestly at most what LetGo leaves and kLargeAhead with a second or two of a fight's.
    static constexpr std::size_t kMostHeard = 2 * (kMost + kMostLarge);
    static constexpr int         kLargeAhead = 128;  // of those, told a player and not said to be in: less than goes in in kTellAgain

    // Three or more may play (s14-named-gone's bound; DC1 coop_items_tell.cpp g_known: a change has one id for good, and a list of who has it): the group
    // names every find as it makes it, and a player cut off is told the group's own words from its first missed frame on, under their first names. So what
    // went in here is kept as long as a cut to come may ask for it, though everybody has it. With two, nobody could have been told those words, and nothing
    // is kept for it (kept_looks.hpp).
    void ForMore(bool more) {
        more_ = more;
    }
    // The frame whose step or commands the next words come of.
    void At(Tick frame) {
        at_ = more_ ? frame : -1;
    }
    // The group's epoch from that frame on.
    void Epoch(std::uint32_t epoch, Tick from);
    // The player lacks what went in here from that frame on: its copy was cut off before it (OutCommand::lacks).
    void LackedBy(PlayerNo player, Tick from);
    // Where every player's count stood in the epoch of that frame, as it began: for the copy cut off, whose own finds took those numbers since. Nothing: this
    // copy was not here then.
    struct Counts {
        std::uint32_t epoch = 0;
        std::uint32_t number[kMaxPlayers] = {}, large[kMaxPlayers] = {};
    };
    std::optional<Counts>          StoodAt(const WordsHad &had, Tick from) const;
    static std::vector<WorldCommand> Said(const Counts &counts, wire::PlayerSet session); // as they are said, a word a player, in order
    static bool PutStood(const WorldCommand &words, WordsHad &had); // ... and put in, by the cut group's own command; false: no such word
    // This copy's group found it (in its record and its table already). has: the players in the group.
    void Found(const WorldCommand &words, wire::PlayerSet has);
    // Another group's copy told it. False: kept already, or no room (kMostHeard).
    bool Heard(const WorldCommand &words);
    // This copy's group puts it in, by whoever's command: kept here too, so whichever copy leads can tell it (DC1's Compare takes all that
    // is in the world's lists, whichever way it came).
    void Given(const WorldCommand &words);
    // A command of this copy's group brought it: what goes in now, in order. Itself, with those of its look held till here; none: it is held, or it is
    // not its stream's next. The same on every copy: what is held is in each one's list and table, an arriver's too.
    std::vector<WorldCommand> Arrives(const WorldCommand &words, WordsHad &had);
    // A stream's words past this one were found in frames this copy's group took otherwise than it did (a cut: link link_cut.ipp): none of
    // that stream, found anew under another.
    void TakeBack(std::uint32_t epoch, PlayerNo player, std::uint32_t last);
    // Those players said these are in their group's record.
    void HasThem(wire::PlayerSet players, const WordsMark &mark);

    // What to tell this player now, in order. again: what was told long ago too (the channel owes it nothing).
    std::vector<WorldCommand> ToTell(PlayerNo to, Tick now, bool again);
    // What this copy's player gives its group now, in order, `most` at most. things: whether the group has room for a thing with an id
    // (sync-items ThingsMayCome): without it its stream stands at its first. large: so many parts of larger things beside them.
    std::vector<WorldCommand> ToGive(PlayerNo giver, std::optional<PlayerNo> leader, wire::PlayerSet group, const WordsHad &had, Tick now, int most,
                                     bool things = true, int large = 0);

    // Lets go of what is in here and in with every player apart. Answers how many went past kMost (a bug of nobody answering: said).
    std::size_t LetGo(const WordsHad &had, wire::PlayerSet apart);
    // The newest frame whose words went past kMost: who lacks from there or before can no longer be told all (Lockstep::ToldThrough).
    Tick Gone() const {
        return gone_;
    }
    // This copy is in another group from here (a return): what it told and gave is to be told and given anew.
    void Moved();

    // Whether words of the player's own kept here are not in this copy's group's record yet (a look not whole here goes in nowhere: not waited for).
    bool Lacks(const WordsHad &had, PlayerNo player, bool large = true) const; // (large: larger things, a picture's parts, count too)
    // Whether a word of where the player stands is among those: heard here, whole, and to go in. Its copy played on alone and says all it did since, two
    // commands a frame, the oldest first: till the last of them is in, the record has it where it was, not where it is.
    bool LacksWhere(const WordsHad &had, PlayerNo player) const;

    std::size_t size() const {
        return kept_.size();
    }
    std::size_t TakeMost() { // the most kept at one time since the last ask
        return std::exchange(most_, kept_.size());
    }
    // The whole list, for an arriver. It knows no frame of before it came, so a player dropped by then has none of these: told what it had too, that one
    // finds it in.
    std::vector<unsigned char> Bytes() const;
    // ... put beside this copy's own; false: malformed, or a player's who is not in the session: none taken.
    bool Take(const unsigned char *bytes, std::size_t size, wire::PlayerSet session);

private:
    struct Kept {
        WorldCommand    words;
        wire::PlayerSet has;                        // who said it is in (the group's own by its table)
        Tick            told[kMaxPlayers] = {};     // the frame after the one it was told at (0: not told)
        Tick            lacked = -1;                // the frame this copy first saw its group lack it
        Tick            given = -1;                 // ... and last gave it
        bool            whole = false;              // its look's words from here to the last are all kept
        Tick            in_at = -1;                 // the frame it went in here (-1: not yet, or in another group)
    };
    bool  Add(const WorldCommand &words, wire::PlayerSet has, Tick in_at = -1); // in its stream's order

    std::deque<Kept> kept_;
    std::size_t      most_ = 0;
    std::deque<std::pair<Tick, std::uint32_t>> epochs_; // the group's, each from its frame, as far back as a cut may ask
    Tick             at_ = -1, gone_ = -1;
    wire::PlayerSet  dropped_; // who is, as LetGo last saw (three or more)
    bool             more_ = false;
    bool             heard_said_ = false, streams_said_ = false; // each bound said once
};

} // namespace coop::session
