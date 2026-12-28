// story_call.cpp: the story scene's words between places (story_call.hpp). Jep, 2026-12-17.
#include "coop/players/story_call.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"

namespace coop::story_call {
namespace {

// SHARED, lifetime: session. Each player's words as its own group said them, and as another group's word put them in here.
struct Words {
    std::uint32_t said[kMaxPlayers][kWords] = {};
    std::uint32_t heard[kMaxPlayers][kWords] = {};
};
Words g_words;

// SHARED, lifetime: session. What each starter asked for, by its call's number: held while that call asks, due once it may begin, beginning until
// it is let through.
struct KeptStart {
    enum class Phase : std::uint8_t { kNone, kHeld, kDue, kBegins, kCount };
    Start         start;
    Phase         phase = Phase::kNone;
    std::uint32_t number = 0;
};
KeptStart g_held_starts[kMaxPlayers];

// SHARED, lifetime: tick. The calls heard over before who they asked here had come (TakeCancelled).
bool g_cancelled[kMaxPlayers][kMaxPlayers] = {}; // (its starter's row, then the asked one's)

// SHARED, lifetime: session. The held scene last asked and the step it was asked on (NoteNeed's once a scene, again 4 s after).
struct Asked {
    int           scene = 0;
    unsigned long step = 0;
};
Asked g_need_asked;
constexpr unsigned long kNeedAgainSteps = 4 * kWorldStepsASecond; // (DC1's 4 s)

// SHARED, lifetime: tick. The needs the last step said.
std::vector<Need> g_needs;

// A call: its number, the floor in eight bits, its subject (0 a story scene, else the floor's hero's chr_no plus one) in two, its state in the two low bits. An
// answer: its number, then its Answer in the three low bits.
constexpr int kCallShift = 12, kAnswerShift = 3;
constexpr std::uint32_t kFloors = 1u << 8;
std::uint32_t CallWord(Call call) {
    const std::uint32_t subject = call.floor_hero ? static_cast<std::uint32_t>(call.floor_hero->chr_no()) + 1 : 0;
    return call.state == CallState::kNone ? 0 : call.number << kCallShift | call.floor % kFloors << 4 | subject << 2 | static_cast<std::uint32_t>(call.state);
}

// The newer of what the player's group said and what was heard of it: a player's words come from one group at a time, its numbers grow.
std::uint32_t Now(PlayerNo player, int index) {
    const std::uint32_t said = g_words.said[player.row()][index], heard = g_words.heard[player.row()][index];
    const int           shift = index == 0 ? kCallShift : kAnswerShift;
    return (heard >> shift) > (said >> shift) ? heard : said;
}

// Once a scene, again when asked 4 s after its last ask (DC1 W:19578): false while the same scene was asked within that time.
bool AskedAgain(int scene) {
    const unsigned long step = WorldSteps();
    const Asked         last = std::exchange(g_need_asked, Asked{scene, step});
    return last.scene != scene || step - last.step > kNeedAgainSteps;
}

void Needed(PlayerNo player, int scene, std::optional<PlayerNo> setter) {
    g_needs.push_back(Need{player, setter});
    LogLine("story: player %d is needed for a story scene (scene %d, set off by player %d)\n", player.number(), scene, setter ? setter->number() : 0);
}

// Both stand in one place, as this group knows it: both here, or both elsewhere where their words name one place.
bool Together(PlayerNo a, PlayerNo b) {
    if (InPlace(a) || InPlace(b)) {
        return InPlace(a) && InPlace(b);
    }
    const std::uint32_t stands = SessionRow(a).away.stands;
    return stands != 0 && stands == SessionRow(b).away.stands;
}

// The starter whose story call the player said yes to and is not with yet.
std::optional<PlayerNo> YesTo(PlayerNo player) {
    for (PlayerNo starter : AllPlayers()) {
        const Call call = CallOf(starter);
        if (starter != player && roster::In(player) && roster::In(starter) && call.state == CallState::kAsks && !call.floor_hero && !Together(player, starter) &&
            AnswerCodeOf(player, starter, call.number) == Answer::kYes) {
            return starter;
        }
    }
    return std::nullopt;
}

std::optional<Start> StartIn(PlayerNo starter, KeptStart::Phase phase) {
    const KeptStart &held = g_held_starts[starter.row()];
    return held.phase == phase && held.number == CallOf(starter).number ? std::optional<Start>(held.start) : std::nullopt;
}

} // namespace

std::optional<PlayerNo> WayTo(PlayerNo player) {
    const std::optional<PlayerNo> to = YesTo(player);
    bool                          lowest = true;
    std::optional<PlayerNo>       at = to;
    for (int i = 0; at && *at != player && i < kMaxPlayers; ++i) {
        lowest = lowest && player.row() < at->row();
        at = YesTo(*at);
    }
    return at == player && lowest ? std::nullopt : to;
}

void NoteWaits(PlayerNo goer, PlayerNo refused) {
    g_needs.push_back(Need{goer, refused, true});
}

void NoteNeed(int scene, unsigned persons, std::optional<PlayerNo> setter) {
    if (!AskedAgain(scene) || persons == 0) {
        return;
    }
    const int person = std::countr_zero(persons);
    for (PlayerNo player : AllPlayers()) {
        const std::optional<HeroId> hero = roster::PersonOf(player);
        if (hero && hero->chr_no() == person) {
            Needed(player, scene, setter);
            return;
        }
    }
}

std::uint32_t NextNumber(PlayerNo starter) {
    return CallOf(starter).number + 1;
}

bool Apart(PlayerNo player) {
    return roster::In(player) && !InPlace(player);
}

bool AnyApart() {
    for (PlayerNo player : AllPlayers()) {
        if (Apart(player)) {
            return true;
        }
    }
    return false;
}

bool RefusedApart(PlayerNo starter, int key, const Start &start) {
    if (StartIn(starter, KeptStart::Phase::kBegins)) {
        const std::uint32_t number = CallOf(starter).number;
        bool                asked = true;
        for (PlayerNo player : AllPlayers()) {
            asked = asked && (!Apart(player) || !AnswerOf(player, starter, number).value_or(true));
        }
        BeginsOver(starter);
        if (asked) {
            return false; // (who is apart said no to it)
        }
    }
    if (!AnyApart()) {
        return false;
    }
    if (CallOf(starter).state != CallState::kAsks) {
        const std::uint32_t number = NextNumber(starter);
        SayCall(starter, Call{number, CallState::kAsks});
        LogLine("story: call %u: player %d's way to a story scene is refused while players are apart; they are called\n", static_cast<unsigned>(number),
                starter.number());
    }
    g_held_starts[starter.row()] = KeptStart{start, KeptStart::Phase::kHeld, CallOf(starter).number};
    if (AskedAgain(key)) {
        for (PlayerNo player : AllPlayers()) {
            if (Apart(player)) {
                Needed(player, key, starter);
            }
        }
    }
    return true;
}

std::vector<NotCome> CallsOver(std::uint32_t at) {
    std::vector<NotCome> not_come;
    for (PlayerNo starter : AllPlayers()) {
        const Call call = CallOf(starter);
        if (!roster::In(starter) || !InPlace(starter) || call.state != CallState::kAsks || call.floor_hero) { // (a floor's: seal.cpp ends it)
            continue;
        }
        const std::optional<Start> start = StartIn(starter, KeptStart::Phase::kHeld);
        if (start && at != 0 && start->at != 0 && start->at != at) {
            SayCall(starter, Call{call.number, CallState::kOver});
            BeginsOver(starter);
            LogLine("story: call %u of player %d is dropped: it left the place it asked in\n", static_cast<unsigned>(call.number), starter.number());
            continue;
        }
        bool open = false;
        for (PlayerNo player : AllPlayers()) {
            open = open || (Apart(player) && AnswerOf(player, starter, call.number).value_or(true)); // (no answer yet, or a yes: it comes)
        }
        if (open) {
            continue;
        }
        SayCall(starter, Call{call.number, CallState::kOver});
        LogLine("story: call %u of player %d is over: everyone apart said no to it, or is here\n", static_cast<unsigned>(call.number), starter.number());
        bool came = false;
        for (PlayerNo player : AllPlayers()) {
            if (Apart(player) && AnswerCodeOf(player, starter, call.number) == Answer::kLapsed) {
                not_come.push_back(NotCome{starter, player});
            }
            came = came || (player != starter && InPlace(player) && AnswerOf(player, starter, call.number).value_or(false));
        }
        if (start && start->kind != Start::Kind::kNone && came) {
            g_held_starts[starter.row()].phase = KeptStart::Phase::kDue;
        } else {
            BeginsOver(starter);
        }
    }
    return not_come;
}

std::optional<Start> DueOf(PlayerNo starter) {
    return StartIn(starter, KeptStart::Phase::kDue);
}

std::optional<Start> BeginningOf(PlayerNo starter) {
    return StartIn(starter, KeptStart::Phase::kBegins);
}

void Begins(PlayerNo starter) {
    g_held_starts[starter.row()].phase = KeptStart::Phase::kBegins;
}

void BeginsOver(PlayerNo starter) {
    g_held_starts[starter.row()] = KeptStart{};
}

void ResetCancelled(PlayerNo player) {
    for (int row = 0; row < kMaxPlayers; ++row) {
        g_cancelled[player.row()][row] = g_cancelled[row][player.row()] = false;
    }
}

std::vector<NotCome> TakeCancelled() {
    std::vector<NotCome> cancelled;
    for (PlayerNo starter : AllPlayers()) {
        for (PlayerNo player : AllPlayers()) {
            if (std::exchange(g_cancelled[starter.row()][player.row()], false)) {
                cancelled.push_back(NotCome{starter, player});
            }
        }
    }
    return cancelled;
}

std::vector<Need> TakeNeeds() {
    return std::exchange(g_needs, {});
}

void SayCall(PlayerNo starter, Call call) {
    if (!roster::In(starter)) {
        return;
    }
    g_words.said[starter.row()][0] = CallWord(call);
}

void SayAnswer(PlayerNo player, PlayerNo starter, std::uint32_t number, bool yes) {
    SayAnswer(player, starter, number, yes ? Answer::kYes : Answer::kNo);
}

void SayAnswer(PlayerNo player, PlayerNo starter, std::uint32_t number, Answer answer) {
    if (!roster::In(player) || !roster::In(starter)) {
        return;
    }
    g_words.said[player.row()][1 + starter.row()] = number << kAnswerShift | static_cast<std::uint32_t>(answer);
}

Call CallOf(PlayerNo starter) {
    const std::uint32_t word = Now(starter, 0);
    const std::uint32_t subject = word >> 2 & 3u;
    return Call{word >> kCallShift, static_cast<CallState>(word & 3u), subject != 0 ? HeroId::FromChrNo(static_cast<int>(subject) - 1) : std::nullopt, word >> 4 & (kFloors - 1)};
}

std::optional<Call> AsksFromAway(PlayerNo starter) {
    const Call call = CallOf(starter);
    return roster::In(starter) && !InPlace(starter) && call.state == CallState::kAsks ? std::optional<Call>(call) : std::nullopt;
}

std::optional<Answer> AnswerCodeOf(PlayerNo player, PlayerNo starter, std::uint32_t number) {
    const std::uint32_t word = Now(player, 1 + starter.row());
    return word != 0 && word >> kAnswerShift == number ? std::optional<Answer>(static_cast<Answer>(word & 7u)) : std::nullopt;
}

std::optional<bool> AnswerOf(PlayerNo player, PlayerNo starter, std::uint32_t number) {
    const std::optional<Answer> answer = AnswerCodeOf(player, starter, number);
    return answer ? std::optional<bool>(*answer == Answer::kYes) : std::nullopt;
}

std::uint32_t WordOf(PlayerNo player, int index) {
    return index >= 0 && index < kWords ? g_words.said[player.row()][index] : 0;
}

bool WordFits(int index, std::uint32_t word) {
    if (index < 0 || index >= kWords || word == 0) {
        return index >= 0 && index < kWords;
    }
    const std::uint32_t subject = word >> 2 & 3u;
    return index == 0 ? (word & 3u) != 0 && (word & 3u) < static_cast<std::uint32_t>(CallState::kCount) && word >> kCallShift != 0 &&
                            (subject == 0 ? (word >> 4 & (kFloors - 1)) == 0 : HeroId::FromChrNo(static_cast<int>(subject) - 1).has_value())
                      : word >> kAnswerShift != 0 && (word & 7u) < static_cast<std::uint32_t>(Answer::kCount);
}

void PutWord(PlayerNo player, int index, std::uint32_t word) {
    if (!WordFits(index, word)) {
        return;
    }
    const Call was = CallOf(player);
    g_words.heard[player.row()][index] = word;
    const Call now = CallOf(player);
    if (index != 0 || was.state != CallState::kAsks || was.floor_hero || now.state == CallState::kAsks || InPlace(player)) {
        return;
    }
    for (PlayerNo one : AllPlayers()) { // (who said no, or gave it up, waits for nothing; who asks one it calls itself comes to that one)
        const bool comes_here = AnswerCodeOf(player, one, CallOf(one).number) == Answer::kYes;
        if (one != player && roster::In(one) && InPlace(one) && AnswerOf(one, player, was.number).value_or(true) && !comes_here) {
            g_cancelled[player.row()][one.row()] = true;
        }
    }
}

void ResetNeeds() {
    g_need_asked = Asked{};
    g_needs.clear();
}

void Reset() {
    g_words = Words{};
    std::ranges::fill(g_held_starts, KeptStart{});
    (void)TakeCancelled();
    ResetNeeds();
}

void ResetPlayer(PlayerNo player) {
    for (int i = 0; i < kWords; ++i) {
        g_words.said[player.row()][i] = g_words.heard[player.row()][i] = 0;
    }
    for (int row = 0; row < kMaxPlayers; ++row) { // (its next calls are numbered from 1: no old answer is theirs)
        g_words.said[row][1 + player.row()] = g_words.heard[row][1 + player.row()] = 0;
    }
}

// The held starts as numbers: phase, call, kind, place, its four numbers.
using StartWords = std::array<std::array<std::uint32_t, 8>, kMaxPlayers>;

std::vector<unsigned char> Bytes() {
    std::vector<unsigned char> bytes(kBytes);
    static_assert(sizeof(Words) + sizeof(StartWords) == kBytes);
    StartWords starts{};
    for (int row = 0; row < kMaxPlayers; ++row) {
        const KeptStart &held = g_held_starts[row];
        starts[row] = {static_cast<std::uint32_t>(held.phase), held.number, static_cast<std::uint32_t>(held.start.kind), held.start.at};
        std::ranges::transform(held.start.number, starts[row].begin() + 4, [](std::int32_t number) { return static_cast<std::uint32_t>(number); });
    }
    std::memcpy(bytes.data(), &g_words, sizeof g_words);
    std::memcpy(bytes.data() + sizeof g_words, &starts, sizeof starts);
    return bytes;
}

bool Take(std::span<const unsigned char> bytes, bool put) {
    Words      words;
    StartWords starts;
    if (bytes.size() != kBytes) {
        return false;
    }
    std::memcpy(&words, bytes.data(), sizeof words);
    std::memcpy(&starts, bytes.data() + sizeof words, sizeof starts);
    for (const auto &start : starts) {
        if (start[0] >= static_cast<std::uint32_t>(KeptStart::Phase::kCount) || start[2] >= static_cast<std::uint32_t>(Start::Kind::kCount)) {
            return false;
        }
    }
    for (const auto *table : {&words.said, &words.heard}) {
        for (int row = 0; row < kMaxPlayers; ++row) {
            for (int i = 0; i < kWords; ++i) {
                if (!WordFits(i, (*table)[row][i])) {
                    return false;
                }
            }
        }
    }
    if (put) {
        g_words = words;
        for (int row = 0; row < kMaxPlayers; ++row) {
            const auto &from = starts[row];
            KeptStart       &held = g_held_starts[row];
            held = KeptStart{Start{static_cast<Start::Kind>(from[2]), {}, from[3]}, static_cast<KeptStart::Phase>(from[0]), from[1]};
            std::ranges::transform(from.begin() + 4, from.end(), held.start.number, [](std::uint32_t number) { return static_cast<std::int32_t>(number); });
        }
    }
    return true;
}

} // namespace coop::story_call
