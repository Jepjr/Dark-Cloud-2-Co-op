// reader.cpp: the ring's reader (reader.hpp). Jep, 2026-12-20. The gone check is DC1's (coop_split_owner.ipp: the process
// handle signalled, or its exit code set: a killed Vulkan process's handle is signalled late, DC1's spike (e)).
#include "coop/split/reader.hpp"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <thread>
#include <vector>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace coop::split {

namespace {

// A picture's stages (ring.hpp's stamps): queue, line, card, out, held, copy, ring sum to its age; pickup and draw come before its age begins.
constexpr int         kStages = 9;
constexpr const char *kStageNames[kStages] = {"queue", "line", "card", "out", "held", "copy", "ring", "pickup", "draw"};

struct Watched {
    std::uint32_t pid = 0;
    HANDLE        process = nullptr;
    bool          gone = false;
    bool          seen = false; // a picture taken
    std::uint32_t last_seq = 0;
    bool          empty_before = false; // the last look found no new picture
    // this period's look: the picture it took, its slot held until it is counted (Count)
    bool                got = false;
    FrameTag            tag;
    const std::uint8_t *pixels = nullptr;
    std::int64_t        read_ns = 0;
    // each of the last requests: its moment, how long after its period's look it went out, the hashes of that period (made after it)
    std::int64_t asked_ns[64] = {}, look_ns[64] = {}, hashes_ns[64] = {};
    std::uint32_t newest = 0;
    std::vector<long long> look_us, read_us, hash_us, sec_ages_us;
    long long     answers = 0, late = 0, late_hash_first = 0;
    // the second's and the run's counts
    long long sec_new = 0, sec_lost = 0, sec_repeats = 0, sec_unequal = 0, sec_over = 0, sec_age_max = 0;
    long long taken = 0, lost = 0, repeats = 0, unequal = 0, verified = 0, over = 0;
    long long private_max = 0, working_max = 0;
    std::vector<long long> ages_us;
    std::vector<long long> stages_us[kStages]; // each taken picture's, by stage
    std::vector<long long> alone_us;           // the card's time of a picture that was the only copy on it
    long long              depths = 0, piped = 0, undrawn = 0, card_mb_max = -1;
};

std::string Format(const char *format, ...) __attribute__((format(printf, 1, 2)));
std::string Format(const char *format, ...) {
    char    line[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    return line;
}

long long AtPercent(std::vector<long long> values, double percent) {
    if (values.empty()) {
        return -1;
    }
    std::sort(values.begin(), values.end());
    const std::size_t at = std::min(values.size() - 1, static_cast<std::size_t>(percent / 100.0 * static_cast<double>(values.size())));
    return values[at];
}

long long Mean(const std::vector<long long> &values) {
    long long sum = 0;
    for (const long long value : values) {
        sum += value;
    }
    return values.empty() ? -1 : sum / static_cast<long long>(values.size());
}

std::uint64_t Filetime(FILETIME f) { return (static_cast<std::uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime; }

} // namespace

// LOCAL to the reader's owner, lifetime: process (from Start to Stop): never game state.
struct ReaderRun {
    Ring                   &ring;
    ReaderOptions           options;
    ReaderSay               say;
    std::atomic<bool>       stop{false};
    std::atomic<bool>       done{true};
    Watched                 views[kViews];
    long long               periods = 0;
    long long               wake_late_max_us = 0, sec_wake_late_max_us = 0, woke_late = 0;

    ReaderRun(Ring &r, ReaderOptions o, ReaderSay s) : ring(r), options(o), say(std::move(s)) {}

    void Look(int v, std::int64_t now) {
        Watched            &w = views[v];
        const std::uint32_t pid = ring.Pid(v);
        if (pid == 0) {
            return;
        }
        if (pid != w.pid) {
            if (w.process != nullptr) {
                CloseHandle(w.process);
            }
            w = Watched{};
            w.pid = pid;
            w.process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        }
        if (w.gone) {
            return;
        }
        DWORD      code = STILL_ACTIVE;
        const bool by_handle = !options.heartbeat_only && w.process != nullptr &&
                               (WaitForSingleObject(w.process, 0) == WAIT_OBJECT_0 || (GetExitCodeProcess(w.process, &code) && code != STILL_ACTIVE));
        const bool by_beat = options.heartbeat_only && w.seen && now - ring.BeatNs(v) > options.silent_ns;
        if (by_handle || by_beat) {
            w.gone = true;
            double after_exit_ms = -1.0;
            FILETIME created, exited, kernel, user, now_ft;
            GetSystemTimePreciseAsFileTime(&now_ft);
            if (w.process != nullptr && GetProcessTimes(w.process, &created, &exited, &kernel, &user) && Filetime(exited) != 0) {
                after_exit_ms = static_cast<double>(Filetime(now_ft) - Filetime(exited)) / 10000.0;
            }
            const std::int64_t ending = ring.EndingNs(v);
            say(Format("split: view %d gone pid=%u by=%s after_end_ms=%.2f after_exit_ms=%.2f", v, pid, by_handle ? "handle" : "heartbeat",
                       ending != 0 ? static_cast<double>(now - ending) / 1e6 : -1.0, after_exit_ms));
            if (options.gone) {
                options.gone(v);
            }
            return;
        }
        const std::int64_t began = NowNs();
        w.got = ring.BeginRead(v, w.last_seq, w.tag, w.pixels);
        if (w.got) {
            ring.Taken(v, w.tag.seq);
        }
        w.read_ns = NowNs() - began;
    }

    // DCO-578: after the reads of every view, so an answer has the period to come; a copy that is gone is asked for nothing.
    void Ask(int v, std::int64_t now) {
        Watched &w = views[v];
        if (w.pid == 0 || w.gone || (options.asked && !options.asked(v))) {
            return;
        }
        const std::int64_t  asked_ns = NowNs();
        const std::uint32_t at = ring.Request(v, asked_ns) & 63;
        w.newest = at;
        w.asked_ns[at] = asked_ns;
        w.look_ns[at] = asked_ns - now;
        w.hashes_ns[at] = 0;
        w.look_us.push_back((asked_ns - now) / 1000);
    }

    // What a look found, once every view is asked for its next: the hash is a test's, no work of a window, so no request waits for it. The
    // picture's slot is the reader's until EndRead: a view publishes into the other two. Returns the hash's time.
    std::int64_t Count(int v, std::int64_t now) {
        Watched &w = views[v];
        if (w.pid == 0 || w.gone) {
            return 0;
        }
        if (!w.got) {
            if (w.seen) {
                w.sec_repeats++;
                w.empty_before = true;
                (ring.ShownSeq(v) != w.last_seq ? w.piped : w.undrawn)++;
            }
            return 0;
        }
        w.got = false;
        const FrameTag &tag = w.tag;
        std::int64_t    hash_ns = 0;
        if (options.take) {
            options.take(v, tag, w.pixels);
        }
        if (options.verify && tag.hash != 0) {
            const std::int64_t began = NowNs();
            w.verified++;
            if (Hash(w.pixels, static_cast<std::size_t>(tag.width) * tag.height * 4) != tag.hash) {
                w.sec_unequal++;
            }
            hash_ns = NowNs() - began;
            w.hash_us.push_back(hash_ns / 1000);
        }
        ring.EndRead(v);
        w.read_us.push_back(w.read_ns / 1000);
        const long long age_us = (now - tag.shown_ns) / 1000;
        if (w.seen && tag.seq > w.last_seq + 1) {
            w.sec_lost += tag.seq - w.last_seq - 1;
        }
        w.seen = true;
        w.last_seq = tag.seq;
        w.sec_new++;
        w.sec_age_max = std::max(w.sec_age_max, age_us);
        w.sec_over += tag.tick_ns > 0 && now - tag.shown_ns > tag.tick_ns ? 1 : 0;
        w.ages_us.push_back(age_us);
        w.sec_ages_us.push_back(age_us);
        const std::int64_t at[] = {tag.shown_ns, tag.queued_ns, tag.reached_ns, tag.carded_ns, tag.ready_ns, tag.publishing_ns, tag.published_ns, now};
        long long took_us[kStages] = {};
        for (int stage = 0; stage + 2 < kStages; stage++) {
            took_us[stage] = (at[stage + 1] - at[stage]) / 1000;
            w.stages_us[stage].push_back(took_us[stage]);
        }
        if (tag.request != 0) {
            took_us[kStages - 2] = (tag.picked_ns - tag.asked_ns) / 1000;
            took_us[kStages - 1] = (tag.shown_ns - tag.picked_ns) / 1000;
            w.stages_us[kStages - 2].push_back(took_us[kStages - 2]);
            w.stages_us[kStages - 1].push_back(took_us[kStages - 1]);
            // Late by itself, however long it was held: not in the ring a period after the look its request followed. And late had the
            // request waited for that period's hashes too, as it did before: the same answer, the same run.
            const std::uint32_t asked = tag.request & 63;
            bool                late = false, late_hash_first = false;
            if (w.asked_ns[asked] == tag.asked_ns) { // (this reader's own request)
                const std::int64_t own = w.look_ns[asked] + (tag.ready_ns - tag.asked_ns) + (tag.published_ns - tag.publishing_ns);
                late = own >= options.period_ns;
                late_hash_first = own + w.hashes_ns[asked] >= options.period_ns;
                w.answers++;
                w.late += late ? 1 : 0;
                w.late_hash_first += late_hash_first ? 1 : 0;
            }
            if (w.empty_before || late_hash_first) {
                std::string stages;
                for (int stage = 0; stage < kStages; stage++) {
                    stages += Format(" %s=%lld", kStageNames[stage], took_us[stage]);
                }
                say(Format("split: late view=%d seq=%u waited=%d late=%d hash_first=%d asked_to_published=%lld%s", v, tag.seq, w.empty_before ? 1 : 0,
                           late ? 1 : 0, late_hash_first ? 1 : 0, (tag.published_ns - tag.asked_ns) / 1000, stages.c_str()));
            }
        }
        w.empty_before = false;
        w.depths += tag.depth;
        if (tag.depth == 1) {
            w.alone_us.push_back((tag.carded_ns - tag.queued_ns) / 1000);
        }
        return hash_ns;
    }

    void Second() {
        for (int v = 0; v < kViews; v++) {
            Watched &w = views[v];
            if (w.pid == 0) {
                continue;
            }
            PROCESS_MEMORY_COUNTERS_EX memory{};
            memory.cb = sizeof memory;
            long long private_mb = -1, working_mb = -1;
            if (!w.gone && w.process != nullptr &&
                K32GetProcessMemoryInfo(w.process, reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&memory), sizeof memory)) {
                private_mb = static_cast<long long>(memory.PrivateUsage >> 20);
                working_mb = static_cast<long long>(memory.WorkingSetSize >> 20);
                w.private_max = std::max(w.private_max, private_mb);
                w.working_max = std::max(w.working_max, working_mb);
            }
            w.card_mb_max = std::max<long long>(w.card_mb_max, w.gone ? -1 : ring.CardMemoryMb(v));
            say(Format("split: second view=%d pid=%u new=%lld lost=%lld repeats=%lld unequal=%lld age_max_us=%lld age_p50_us=%lld over_tick=%lld private_mb=%lld "
                       "working_mb=%lld wake_late_max_us=%lld",
                       v, w.pid, w.sec_new, w.sec_lost, w.sec_repeats, w.sec_unequal, w.sec_age_max, AtPercent(w.sec_ages_us, 50), w.sec_over, private_mb, working_mb,
                       sec_wake_late_max_us));
            w.taken += w.sec_new, w.lost += w.sec_lost, w.repeats += w.sec_repeats, w.unequal += w.sec_unequal, w.over += w.sec_over;
            w.sec_new = w.sec_lost = w.sec_repeats = w.sec_unequal = w.sec_over = w.sec_age_max = 0;
            w.sec_ages_us.clear();
            if (!options.totals) {
                w.ages_us.clear(), w.look_us.clear(), w.read_us.clear(), w.hash_us.clear(), w.alone_us.clear();
                for (std::vector<long long> &stage : w.stages_us) {
                    stage.clear();
                }
            }
        }
        sec_wake_late_max_us = 0;
    }

    std::int64_t second = 0; // when the next second's lines are due

    // One period: every view's newest taken, every live view asked for its next, then what was taken counted (and handed over).
    void Period(std::int64_t now) {
        periods++;
        for (int v = 0; v < kViews; v++) {
            Look(v, now);
        }
        for (int v = 0; v < kViews; v++) {
            Ask(v, now);
        }
        std::int64_t hashes_ns = 0;
        for (int v = 0; v < kViews; v++) {
            hashes_ns += Count(v, now);
        }
        for (Watched &w : views) {
            w.hashes_ns[w.newest] = hashes_ns;
        }
        if (now >= second) {
            if (second != 0) {
                Second();
            }
            second = std::max(second, now - 1'000'000'000) + 1'000'000'000;
        }
    }

    void Run() {
        HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        std::int64_t due = NowNs();
        second = due + 1'000'000'000;
        while (!stop.load()) {
            due += options.period_ns;
            const std::int64_t wait = due - NowNs();
            if (wait > 0 && timer != nullptr) {
                LARGE_INTEGER relative;
                relative.QuadPart = -std::max<std::int64_t>(1, wait / 100);
                SetWaitableTimer(timer, &relative, 0, nullptr, nullptr, FALSE);
                WaitForSingleObject(timer, INFINITE);
            } else if (wait > 0) {
                Sleep(static_cast<DWORD>(wait / 1'000'000));
            }
            const std::int64_t now = NowNs();
            const long long    late_us = (now - due) / 1000;
            sec_wake_late_max_us = std::max(sec_wake_late_max_us, late_us);
            wake_late_max_us = std::max(wake_late_max_us, late_us);
            woke_late += late_us > 2000 ? 1 : 0;
            if (now - due > options.period_ns) {
                due = now; // (a late wake starts the periods again from now: never a burst of reads to catch up)
            }
            Period(now);
        }
        if (timer != nullptr) {
            CloseHandle(timer);
        }
        Second();
        for (int v = 0; v < kViews; v++) {
            const Watched &w = views[v];
            if (w.pid == 0) {
                continue;
            }
            say(Format("split: total view=%d taken=%lld lost=%lld repeats=%lld unequal=%lld verified=%lld age_p50_us=%lld age_p99_us=%lld "
                       "age_max_us=%lld over_tick=%lld private_mb_max=%lld working_mb_max=%lld card_mb_max=%lld",
                       v, w.taken, w.lost, w.repeats, w.unequal, w.verified, AtPercent(w.ages_us, 50), AtPercent(w.ages_us, 99),
                       AtPercent(w.ages_us, 100), w.over, w.private_max, w.working_max, w.card_mb_max));
            std::string stages;
            for (int stage = 0; stage < kStages; stage++) {
                stages += Format(" %s=%lld/%lld", kStageNames[stage], Mean(w.stages_us[stage]), AtPercent(w.stages_us[stage], 99));
            }
            say(Format("split: stages view=%d%s depth_mean=%.2f alone=%zu alone_card_p99_us=%lld empty_piped=%lld empty_undrawn=%lld", v,
                       stages.c_str(), w.ages_us.empty() ? 0.0 : static_cast<double>(w.depths) / static_cast<double>(w.ages_us.size()),
                       w.alone_us.size(), AtPercent(w.alone_us, 99), w.piped, w.undrawn));
            say(Format("split: asks view=%d look_to_request=%lld/%lld read=%lld/%lld hash=%lld/%lld answers=%lld late=%lld late_hash_first=%lld", v,
                       Mean(w.look_us), AtPercent(w.look_us, 99), Mean(w.read_us), AtPercent(w.read_us, 99), Mean(w.hash_us), AtPercent(w.hash_us, 99),
                       w.answers, w.late, w.late_hash_first));
        }
        say(Format("split: reader periods=%lld period_us=%lld wake_late_max_us=%lld woke_late=%lld ring_mb=%llu", periods,
                   static_cast<long long>(options.period_ns / 1000), wake_late_max_us, woke_late,
                   static_cast<unsigned long long>(ring.Bytes() >> 20)));
        done.store(true);
    }
};

Reader::Reader(Ring &ring, ReaderOptions options, ReaderSay say) : state_(std::make_unique<ReaderRun>(ring, options, std::move(say))) {}

Reader::~Reader() { Stop(); }

void Reader::Start() {
    if (!state_->done.load()) {
        return;
    }
    state_->done.store(false);
    state_->stop.store(false);
    std::thread([s = state_.get()] { s->Run(); }).detach(); // (detached: a process that ends with it running ends it too)
}

void Reader::Stop() {
    state_->stop.store(true);
    for (int i = 0; i < 1000 && !state_->done.load(); i++) {
        Sleep(1);
    }
}

void Reader::Step() { state_->Period(NowNs()); }

} // namespace coop::split
