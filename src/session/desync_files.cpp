// desync_files.cpp: a desync's files (desync_files.hpp). Jep, 2026-12-14. DC1's writer (netplay_checksum.cpp, coop-desyncfiles
// and coop-desyncreg) in its shape: the frame copies and hands on, the thread writes and keeps the last four.
#include "coop/session/desync_files.hpp"

#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <fstream>
#include <system_error>
#include <utility>

#include "coop/core/log_folder.hpp"
#include "coop/core/switches.hpp"
#include "coop/core/log_line.hpp"

namespace coop::session {
namespace {

std::string Players(wire::PlayerSet set) {
    std::string out;
    for (PlayerNo player : AllPlayers()) {
        if (set.Has(player)) {
            out += (out.empty() ? "p" : " p") + std::to_string(player.number());
        }
    }
    return out.empty() ? "none" : out;
}

std::string Hex(std::uint64_t value) {
    char text[20];
    std::snprintf(text, sizeof text, "%016" PRIx64, value);
    return text;
}

// This copy's file's frame ("desync[-what]-p<n>-<frame>.<ext>", own "-p<n>-"): empty when the file is not this copy's.
std::string FrameOf(const std::filesystem::path &file, const std::string &own) {
    const std::string name = file.filename().string();
    const std::size_t at = name.rfind(own);
    const std::size_t dot = name.rfind('.');
    if (name.rfind("desync-", 0) != 0 || at == std::string::npos || dot == std::string::npos || dot <= at + own.size()) {
        return {};
    }
    const std::string frame = name.substr(at + own.size(), dot - at - own.size());
    return frame.find_first_not_of("0123456789") == std::string::npos ? frame : std::string();
}

double MsSince(std::chrono::steady_clock::time_point began) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
}

} // namespace

DesyncFiles::DesyncFiles(Settings settings) : settings_(std::move(settings)), held_(kHeldFrames) {}

DesyncFiles::~DesyncFiles() {
    Stop();
}

std::filesystem::path DesyncFiles::Folder() const {
    if (!settings_.folder.empty()) {
        return settings_.folder;
    }
    const std::filesystem::path log = LogFolder();
    return (log.empty() ? settings_.save_folder : log) / "desync";
}

int DesyncFiles::written() const {
    std::lock_guard<std::mutex> hold(lock_);
    return written_;
}

void DesyncFiles::Hold(Tick frame, std::vector<unsigned char> &bytes, double walk_us) {
    walk_us_sum_ += walk_us;
    walk_us_max_ = std::max(walk_us_max_, walk_us);
    ++walks_;
    Held &slot = held_[static_cast<std::size_t>(frame % kHeldFrames)];
    slot.frame = frame;
    std::swap(slot.bytes, bytes);
    bytes.clear();
}

void DesyncFiles::Found(const Desync &desync, const LockstepSettings &settings, const std::optional<Group> &group, Tick next,
                        const std::vector<std::uint64_t> &theirs, const std::function<const std::vector<std::uint64_t> *(Tick)> &kept) {
    const auto   began = std::chrono::steady_clock::now();
    const bool   inline_writes = SwitchOn(TestSwitch::kDesyncFilesInline);
    DesyncReport report;
    report.desync = desync;
    for (PlayerNo player : AllPlayers()) {
        if (settings.own.Has(player)) {
            report.copy = player;
            break;
        }
    }
    report.own = settings.own;
    report.session = settings.session;
    report.in = group ? group->in : wire::PlayerSet{};
    report.leader = group ? group->leader : std::nullopt;
    report.next = next;
    report.parts = settings.parts;
    report.theirs = theirs;
    report.first = std::max<Tick>(0, desync.frame - kDesyncAround);
    for (Tick frame = report.first; frame <= desync.frame + kDesyncAround && frame < next; ++frame) {
        const std::vector<std::uint64_t> *sums = kept(frame);
        report.sums.push_back(sums != nullptr ? *sums : std::vector<std::uint64_t>{});
    }
    const Held &slot = held_[static_cast<std::size_t>(desync.frame % kHeldFrames)];
    if (slot.frame == desync.frame && !slot.bytes.empty()) {
        report.bytes = slot.bytes; // (a copy: the ring's buffer goes on being reused)
        report.held_bytes = slot.bytes.size();
    }
    report.walks = walks_;
    report.walk_us_mean = walks_ > 0 ? walk_us_sum_ / static_cast<double>(walks_) : 0.0;
    report.walk_us_max = walk_us_max_;
    const Tick frame = desync.frame;
    bool       queued = false;
    if (inline_writes) {
        report.handed_ms = MsSince(began);
        Write(report);
    } else {
        std::lock_guard<std::mutex> hold(lock_);
        if (!stop_) {
            report.handed_ms = MsSince(began);
            jobs_.push_back(std::move(report));
            if (!thread_.joinable()) {
                thread_ = std::thread([this] { Run(); });
            }
            wake_.notify_one();
            queued = true;
        }
    }
    char line[256];
    std::snprintf(line, sizeof line, "row: desync files handed frame=%lld next=%lld ms=%.2f inline=%d%s", static_cast<long long>(frame),
                  static_cast<long long>(next), MsSince(began), inline_writes ? 1 : 0,
                  inline_writes || queued ? "" : " (the link closed: not written)");
    coop::LogTold(settings_.told, line);
}

void DesyncFiles::Stop() {
    {
        std::lock_guard<std::mutex> hold(lock_);
        stop_ = true;
    }
    wake_.notify_one();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void DesyncFiles::Run() {
    for (;;) {
        DesyncReport report;
        {
            std::unique_lock<std::mutex> hold(lock_);
            wake_.wait(hold, [this] { return stop_ || !jobs_.empty(); });
            if (jobs_.empty()) {
                return; // (stopped, everything written)
            }
            report = std::move(jobs_.front());
            jobs_.pop_front();
        }
        Write(report);
    }
}

// The writer thread's (the game thread's under the twin): the files, then the keep list over this copy's files in the folder.
void DesyncFiles::Write(const DesyncReport &report) {
    namespace fs = std::filesystem;
    const auto        began = std::chrono::steady_clock::now();
    const fs::path    folder = Folder();
    const Desync     &d = *report.desync;
    const std::string own = "-p" + std::to_string(report.copy ? report.copy->number() : 0) + "-";
    const std::string frame = std::to_string(static_cast<long long>(d.frame));
    std::error_code   error;
    int               files = 0;
    fs::create_directories(folder, error);
    const auto write = [&](const std::string &name, const void *bytes, std::size_t size) {
        if (settings_.before_file) {
            settings_.before_file();
        }
        if (settings_.slow_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(settings_.slow_ms));
        }
        std::ofstream out(folder / name, std::ios::binary | std::ios::trunc);
        out.write(static_cast<const char *>(bytes), static_cast<std::streamsize>(size));
        files += out.good() ? 1 : 0;
    };

    std::string text;
    text += "desync frame " + frame + ": part " + d.part + " differs: this copy " + Hex(d.mine) + ", player " +
            std::to_string(d.from.number()) + "'s copy " + Hex(d.theirs) + "\n";
    text += "build " + (settings_.build.empty() ? std::string("unnamed") : settings_.build) + "\n";
    text += "copy p" + std::to_string(report.copy ? report.copy->number() : 0) + ": players " + Players(report.own) + "; session " + Players(report.session) +
            "; group at the frame " + Players(report.in) + ", leader " +
            (report.leader ? "p" + std::to_string(report.leader->number()) : std::string("none")) + "\n";
    char handed[160];
    std::snprintf(handed, sizeof handed, "next %lld: found and handed on in %.2f ms\n", static_cast<long long>(report.next), report.handed_ms);
    text += handed;
    char walk[200];
    std::snprintf(walk, sizeof walk, "the sum's walk with its bytes held: mean %.1f us, worst %.1f us over %lld frames\n", report.walk_us_mean,
                  report.walk_us_max, report.walks);
    text += walk;
    text += report.held_bytes > 0 ? "bytes: frame " + frame + " held, " + std::to_string(report.held_bytes) + " bytes (desync-bytes" + own + frame + ".bin)\n"
                                  : "bytes: not held (frame " + frame + " is not among the last " + std::to_string(kHeldFrames) + " this copy summed)\n";
    text += "parts";
    for (const std::string &part : report.parts) {
        text += "\t" + part;
    }
    text += "\n";
    for (std::size_t i = 0; i < report.sums.size(); ++i) {
        text += "mine " + std::to_string(static_cast<long long>(report.first) + static_cast<long long>(i));
        if (report.sums[i].empty()) {
            text += "\t-";
        }
        for (std::uint64_t sum : report.sums[i]) {
            text += "\t" + Hex(sum);
        }
        text += "\n";
    }
    text += "theirs " + frame;
    for (std::uint64_t sum : report.theirs) {
        text += "\t" + Hex(sum);
    }
    text += "\n";
    write("desync" + own + frame + ".txt", text.data(), text.size());
    if (!report.bytes.empty()) {
        std::vector<unsigned char> bytes(kDesyncBytesMark, kDesyncBytesMark + sizeof kDesyncBytesMark);
        const auto                 at = static_cast<std::uint64_t>(d.frame);
        for (int i = 0; i < 8; ++i) { // (the frame, little-endian)
            bytes.push_back(static_cast<unsigned char>(at >> (8 * i)));
        }
        bytes.insert(bytes.end(), report.bytes.begin(), report.bytes.end());
        write("desync-bytes" + own + frame + ".bin", bytes.data(), bytes.size());
    }

    // The last kDesyncKeep of this copy's: the link's first, then the newest (this link's in the order written, then older ones
    // by their files' times); other copies' files stay.
    std::vector<std::string> keep;
    {
        std::lock_guard<std::mutex> hold(lock_);
        if (first_.empty() && files > 0) {
            first_ = frame;
        }
        mine_.erase(std::remove(mine_.begin(), mine_.end(), frame), mine_.end());
        if (files > 0) {
            mine_.push_back(frame);
            ++written_;
        }
        if (!first_.empty()) {
            keep.push_back(first_);
        }
        for (auto it = mine_.rbegin(); it != mine_.rend() && static_cast<int>(keep.size()) < kDesyncKeep; ++it) {
            if (std::find(keep.begin(), keep.end(), *it) == keep.end()) {
                keep.push_back(*it);
            }
        }
    }
    std::vector<std::pair<fs::file_time_type, std::string>> older; // (each older frame's newest file)
    std::vector<std::pair<std::string, fs::path>>          own_files;
    for (const fs::directory_entry &entry : fs::directory_iterator(folder, error)) {
        const std::string f = FrameOf(entry.path(), own);
        if (f.empty()) {
            continue;
        }
        own_files.emplace_back(f, entry.path());
        const fs::file_time_type when = entry.last_write_time(error);
        auto have = std::find_if(older.begin(), older.end(), [&](const auto &one) { return one.second == f; });
        if (have == older.end()) {
            older.emplace_back(when, f);
        } else {
            have->first = std::max(have->first, when);
        }
    }
    std::sort(older.begin(), older.end(), [](const auto &x, const auto &y) { return x.first > y.first; });
    for (const auto &one : older) {
        if (static_cast<int>(keep.size()) < kDesyncKeep && std::find(keep.begin(), keep.end(), one.second) == keep.end()) {
            keep.push_back(one.second);
        }
    }
    int removed = 0;
    for (const auto &[f, path] : own_files) {
        if (std::find(keep.begin(), keep.end(), f) == keep.end() && fs::remove(path, error)) {
            ++removed;
        }
    }
    std::string kept;
    for (const std::string &f : keep) {
        if (std::any_of(own_files.begin(), own_files.end(), [&](const auto &one) { return one.first == f; })) {
            kept += (kept.empty() ? "" : " ") + f;
        }
    }
    const std::string line = "row: desync files written frame=" + frame + " files=" + std::to_string(files) + " bytes=" +
                             (report.bytes.empty() ? "0" : "1") + " ms=" + std::to_string(static_cast<long long>(MsSince(began))) +
                             " removed=" + std::to_string(removed) + " held=" + std::to_string(report.held_bytes) + " walk_us=" +
                             std::to_string(static_cast<long long>(report.walk_us_mean)) + "/" + std::to_string(static_cast<long long>(report.walk_us_max)) +
                             " kept=" + kept + " folder=" + folder.string();
    coop::LogTold(settings_.told, line);
}

} // namespace coop::session
