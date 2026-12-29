// series_row.cpp: a series of this copy's pictures, for the public page's clips (debug\test\measure\clip_live.py; s13-readme-clips;
// DC1's series-<n>.png, debug\scratch\featdocs). Jep, 2026-12-25. Test hook only: with DC2_ROW_SERIES unset nothing here runs.
//   DC2_ROW_SERIES="<from>:<to>:<every>"  the link ticks <from>..<to> (no session: the row's ticks), every <every>th, each once, so two
//                          linked copies write the same moments, whatever either copy's menu did to its row ticks: this frame's picture in the copy's own folder as
//                          series-<frame>.png, and "row: series frame=<f> tick=<t> link=<l> rate=<r> at_us=<us> ok=<0|1>" in DC2_ROW_LOG:
//                          link: the link's tick (-1 with no session); rate: the game's frames a tick (mgFrameRate); us: this PC's steady clock,
//                          the same for two copies of one PC. A row's tick: the moment's (a boot moment: the frame).
#include "coop/link/link.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

// LOCAL, lifetime: process. The row's own bookkeeping; nothing of the step reads it.
struct SeriesRow {
    bool                  configured = false;
    bool                  live = false; // DC2_ROW_LIVE=1: filmed and cut as the copy runs
    std::FILE            *log = nullptr;
    std::filesystem::path folder;
    long long             from = 0;
    long long             to = -1;
    long long             every = 1;
    long long             said = -1; // the last link tick written
    std::string           take;      // a live set's take: the pictures and their series.txt in a folder of its own (empty: DC2_ROW_SERIES')
    std::string           still;     // ... and a picture asked for this frame
};
SeriesRow g_series_row;

void Configure() {
    if (g_series_row.configured) {
        return;
    }
    g_series_row.configured = true;
    const char *what = std::getenv("DC2_ROW_SERIES");
    const char *log = std::getenv("DC2_ROW_LOG");
    if (log == nullptr || *log == '\0') {
        return;
    }
    if (const char *live = std::getenv("DC2_ROW_LIVE"); live != nullptr && *live == '1') {
        g_series_row.live = true;
        g_series_row.folder = std::filesystem::path(log).parent_path();
        g_series_row.log = std::fopen(log, "a");
        return;
    }
    if (what == nullptr ||
        std::sscanf(what, "%lld:%lld:%lld", &g_series_row.from, &g_series_row.to, &g_series_row.every) != 3 || g_series_row.every < 1) {
        return;
    }
    g_series_row.folder = std::filesystem::path(log).parent_path();
    g_series_row.log = std::fopen(log, "a");
}

// One picture to write: its pixels as the game thread read them back, and its line (ok= is added once written).
struct Picture {
    std::vector<std::uint8_t> pixels;
    std::uint32_t             width = 0, height = 0;
    std::filesystem::path     path;
    std::string               line;
    std::string               listed; // a live take's line of its series.txt: link tick, frame, rate, clock, row tick
};

// The PNGs are written on a thread of their own: a write of 800 ms on the game's thread made the copy fall behind and play its frames
// undrawn, the same picture over and over. Join: after the last tick filmed, or at the copy's end.
class PictureWriter {
public:
    ~PictureWriter() { Join(); }

    void Put(Picture picture) {
        std::unique_lock lock(mutex_);
        room_.wait(lock, [this] { return queue_.size() < kMostWaiting; });
        queue_.push_back(std::move(picture));
        if (!thread_.joinable()) {
            done_ = false;
            thread_ = std::thread([this] { Run(); });
        }
        more_.notify_one();
    }

    void Join() {
        {
            std::lock_guard lock(mutex_);
            done_ = true;
        }
        more_.notify_one();
        if (thread_.joinable()) {
            thread_.join();
        }
    }

private:
    static constexpr std::size_t kMostWaiting = 256;

    void Run() {
        for (;;) {
            std::unique_lock lock(mutex_);
            more_.wait(lock, [this] { return done_ || !queue_.empty(); });
            if (queue_.empty()) {
                return;
            }
            Picture picture = std::move(queue_.front());
            queue_.pop_front();
            lock.unlock();
            room_.notify_one();
            const bool ok = !picture.pixels.empty() && gfx::WritePng(picture.path, picture.pixels.data(), picture.width, picture.height);
            std::fprintf(g_series_row.log, "%s ok=%d\n", picture.line.c_str(), ok ? 1 : 0);
            std::fflush(g_series_row.log);
            if (ok && !picture.listed.empty()) {
                std::ofstream(picture.path.parent_path() / "series.txt", std::ios::app) << picture.listed;
            }
        }
    }

    std::mutex              mutex_;
    std::condition_variable more_, room_;
    std::deque<Picture>     queue_;
    bool                    done_ = false;
    std::thread             thread_;
};
// LOCAL, lifetime: process. The row's own pictures on their way to the disk; nothing of the step reads it.
PictureWriter g_series_writer;

// This frame's picture on its way to that file.
void Take(std::filesystem::path path, long long frame, long long tick, long long at, bool listed) {
    Picture picture;
    picture.path = std::move(path);
    if (!(gfx::ReadbackTexture(gfx::kPreviousFrame, picture.pixels, picture.width, picture.height) ||
          gfx::ReadbackFrame(picture.pixels, picture.width, picture.height))) {
        picture.pixels.clear();
    }
    const long long us =
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    char line[200];
    std::snprintf(line, sizeof line, "row: series frame=%lld tick=%lld link=%lld rate=%d at_us=%lld", frame, tick, at,
                  static_cast<int>(mgFrameRate), us);
    picture.line = line;
    if (listed) {
        std::snprintf(line, sizeof line, "%lld %lld %d %lld %lld\n", at, frame, static_cast<int>(mgFrameRate), us, tick);
        picture.listed = line;
    }
    g_series_writer.Put(std::move(picture));
}

} // namespace

void coop::testhooks::SeriesRowFrame(long long frame, long long tick) {
    Configure();
    SeriesRow &row = g_series_row;
    if (row.log == nullptr) {
        return;
    }
    const link::Now now = link::Status();
    const long long at = now.linked ? static_cast<long long>(now.next) - 1 : -1LL;
    const long long when = at >= 0 ? at : tick;
    if (!row.still.empty()) {
        Take(row.folder / ("still-" + std::exchange(row.still, "") + ".png"), frame, tick, at, false);
    }
    if (when > row.to) {
        if (!row.live) { // (a live set films again: its writer goes on beside the game)
            g_series_writer.Join();
        }
        return;
    }
    if (when < row.from || when % row.every != 0 || when == row.said) {
        return;
    }
    row.said = when;
    Take(row.folder / row.take / ("series-" + std::to_string(frame) + ".png"), frame, tick, at, !row.take.empty());
}

void coop::testhooks::SeriesFilm(const std::string &take, int every) {
    Configure();
    SeriesRow &row = g_series_row;
    row.take = take;
    row.every = every > 0 ? every : 1;
    row.from = 0;
    row.to = take.empty() ? -1 : (1LL << 60);
    std::error_code error;
    if (!take.empty()) {
        std::filesystem::create_directories(row.folder / take, error);
    }
}

void coop::testhooks::SeriesStill(const std::string &name) {
    g_series_row.still = name;
}
