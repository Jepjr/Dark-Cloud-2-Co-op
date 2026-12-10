// sound_board.cpp: sound_board.hpp. Jep, 2026-12-21. DC1's coop_audioboard.cpp (Board, Open, ProcessAlive) and coop_audio.cpp's rules.
#include "coop/split/sound_board.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "coop/split/ring.hpp" // Ended

namespace coop::split {
namespace {

constexpr std::uint32_t kMagic = 0x32324253; // 'SB22': this layout; another is another name
constexpr float kHoldTrack = 240.0f, kHoldFight = 30.0f; // 60ths of a second a new answer stands before it is taken: 4 s, 0.5 s
constexpr float kMusicFade = 90.0f, kLoopFade = 15.0f;   // ... and a crossfade, a loop's ramp: 1.5 s, 0.25 s
constexpr float kLoopHold = 1.2f;

} // namespace

// SHARED between the output's copies on this PC (the mapping), lifetime: process: no game state, never in the step.
struct SoundBoard::Shared {
    struct Slot {
        std::atomic<std::uint32_t> pid;  // its copy (0: free)
        std::atomic<std::uint32_t> lock; // odd while its word is being written; 0: none said yet
        BoardWord                  word;
    } slot[kSlots];
};

std::unique_ptr<SoundBoard> SoundBoard::Open(const std::string &output) {
    std::uint64_t hash = 1469598103934665603ull;
    for (const unsigned char c : output) {
        hash = (hash ^ c) * 1099511628211ull;
    }
    char name[64];
    std::snprintf(name, sizeof name, "Local\\dc2_sound_%08x_%016llx", kMagic, static_cast<unsigned long long>(hash));
    std::unique_ptr<SoundBoard> board(new SoundBoard());
    board->mapping_ = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared), name); // (a new one is zeros)
    if (board->mapping_ == nullptr) {
        return nullptr;
    }
    board->shared_ = static_cast<Shared *>(MapViewOfFile(board->mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)));
    if (board->shared_ == nullptr) {
        return nullptr;
    }
    const std::uint32_t pid = GetCurrentProcessId();
    for (int i = 0; i < kSlots; i++) { // a free slot, or one whose copy has ended
        Shared::Slot &slot = board->shared_->slot[i];
        std::uint32_t was = slot.pid.load();
        if ((was == 0 || was == pid || Ended(was)) && slot.pid.compare_exchange_strong(was, pid)) {
            slot.lock.store(0);
            board->mine_ = i;
            return board;
        }
    }
    return nullptr;
}

SoundBoard::~SoundBoard() {
    if (shared_ != nullptr) {
        if (mine_ >= 0) {
            shared_->slot[mine_].pid.store(0);
        }
        UnmapViewOfFile(shared_);
    }
    if (mapping_ != nullptr) {
        CloseHandle(mapping_);
    }
}

void SoundBoard::Say(const BoardWord &word) {
    Shared::Slot       &slot = shared_->slot[mine_];
    const std::uint32_t lock = slot.lock.load();
    slot.lock.store(lock + 1);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    slot.word = word;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    slot.lock.store(lock + 2);
}

std::vector<BoardWord> SoundBoard::Words() {
    std::vector<BoardWord> out;
    for (int i = 0; i < kSlots; i++) {
        Shared::Slot       &slot = shared_->slot[i];
        const std::uint32_t pid = slot.pid.load();
        if (i == mine_ || pid == 0 || Ended(pid)) {
            last_pid_[i] = 0;
            continue;
        }
        for (int again = 0; again < 100; again++) {
            const std::uint32_t before = slot.lock.load();
            if (before == 0) {
                break; // (nothing said yet)
            }
            if ((before & 1) != 0) {
                continue;
            }
            std::atomic_thread_fence(std::memory_order_seq_cst);
            const BoardWord word = slot.word;
            std::atomic_thread_fence(std::memory_order_seq_cst);
            if (slot.lock.load() == before) {
                last_[i] = word;
                last_pid_[i] = pid;
                break;
            }
        }
        if (last_pid_[i] == pid) {
            out.push_back(last_[i]);
        }
    }
    return out;
}

bool SoundsHeard(float core, float goal) {
    return core > 0.0f && !(goal <= 0.0f && core < 1.0f);
}

bool SongsHeard(float scale, bool plays, bool held) {
    return scale > 0.0f && (plays || !held);
}

BoardWord WordInLoad(const BoardWord &last) {
    BoardWord word;
    word.player = last.player;
    word.order = last.order;
    word.heard = last.heard;
    word.volume = last.volume;
    word.sounds = 0;
    word.songs = 0;
    return word;
}

BoardWord WordAtModeEnd(const BoardWord &last, bool loading) {
    BoardWord word = WordInLoad(last);
    if (!loading) {
        word.player = 0;
        word.heard = 0;
        word.songs = last.player == 0 ? last.songs : 0;
    }
    return word;
}

bool MusicWaits(const BoardWord &mine, const std::vector<BoardWord> &beside) {
    return mine.player == 0 && std::any_of(beside.begin(), beside.end(), [&](const BoardWord &word) {
        return word.player != 0 || (word.order < mine.order && word.songs != 0);
    });
}

int MusicPick(const std::vector<BoardWord> &members, bool *fight) {
    *fight = true;
    for (const BoardWord &member : members) {
        if (member.music.boss != 0) {
            return member.player;
        }
    }
    int best = 0, share = 0;
    for (const BoardWord &member : members) {
        if (member.music.battle > share) {
            share = member.music.battle;
            best = member.player;
        }
    }
    if (best != 0) {
        return best;
    }
    *fight = false;
    std::ptrdiff_t most = 0;
    for (const BoardWord &member : members) { // (in player order: a tie keeps the lower player's track)
        if (member.music.playing == 0 || member.music.track < 0) {
            continue;
        }
        const std::ptrdiff_t count = std::count_if(members.begin(), members.end(), [&](const BoardWord &each) {
            return each.music.playing != 0 && each.music.track == member.music.track;
        });
        if (count > most) {
            most = count;
            best = member.player;
        }
    }
    return best != 0 || members.empty() ? best : members.front().player;
}

void MusicDirector::Alone() {
    *this = MusicDirector{};
}

void MusicDirector::Silent() {
    *this = MusicDirector{};
    gain_ = 0.0f;
}

void MusicDirector::Step(int self, const std::vector<BoardWord> &all, float ticks) {
    std::vector<BoardWord> members;
    std::copy_if(all.begin(), all.end(), std::back_inserter(members), [](const BoardWord &m) { return m.songs != 0; });
    if (members.empty()) {
        members = all; // (none can be heard: as if each could)
    }
    const auto there = [&](int player) {
        return std::any_of(members.begin(), members.end(), [&](const BoardWord &m) { return m.player == player; });
    };
    const bool at_once = !shared_ || !there(heard_); // (its first answer on this output, or the copy heard has gone)
    shared_ = true;
    if (members.empty()) {
        Alone();
        return;
    }
    const BoardWord &first = members.front();
    bool             fight = false;
    const int        pick = MusicPick(members, &fight);
    if (first.player != self && there(first.heard)) {
        heard_ = first.heard; // the lowest player's copy decides; every other takes its word (DC1 DCO-614)
        candidate_ = 0;
    } else if (at_once) {
        heard_ = pick;
        candidate_ = 0;
    } else if (pick == heard_) {
        candidate_ = 0;
    } else {
        if (pick != candidate_) {
            candidate_ = pick;
            held_ = 0.0f;
        }
        held_ += ticks;
        if (held_ >= (fight ? kHoldFight : kHoldTrack)) {
            heard_ = pick;
            candidate_ = 0;
        }
    }
    const float goal = heard_ == self ? 1.0f : 0.0f;
    const float step = at_once ? 1.0f : ticks / kMusicFade;
    gain_ = goal > gain_ ? std::min(goal, gain_ + step) : std::max(goal, gain_ - step);
}

bool LoopHere(int self, const BoardLoop &mine, const std::vector<BoardWord> &members) {
    int   best = self;
    float loudest = -1.0f;
    for (const BoardWord &member : members) { // (in player order: strictly louder, so a tie keeps the lower player)
        const BoardLoop *loop = nullptr;
        if (member.player == self) {
            loop = &mine;
        } else {
            for (const BoardLoop &theirs : member.loops) {
                loop = theirs.key == mine.key ? &theirs : loop;
            }
        }
        if (loop == nullptr) {
            continue; // (its game runs no such loop)
        }
        const float level = member.sounds == 0 ? 0.0f : static_cast<float>(loop->level) * (loop->playing != 0 ? kLoopHold : 1.0f);
        if (level > loudest) {
            loudest = level;
            best = member.player;
        }
    }
    return best == self;
}

float LoopRamp(float gain, bool here, float ticks) {
    return here ? std::min(1.0f, gain + ticks / kLoopFade) : std::max(0.0f, gain - ticks / kLoopFade);
}

} // namespace coop::split
