// face_files.cpp: see face_files.hpp. The folder is monster_faces\<disc>-<version of the drawing>\ beside the save folder, one file of bare pixels a
// model, so that another disc or a newer drawing makes its own. Each is written under a name of its own and only then given its name: a face is
// there whole or not at all. Nothing runs until a face is asked for: a game with no monster to play makes none. Jep, 2026-12-29.
#include "coop/view/faces/face_files.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stop_token>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "coop/core/log_line.hpp"
#include "coop/view/game_api.hpp"

namespace coop::faces {
namespace {

namespace fs = std::filesystem;

constexpr int         kSide = 2 * kShown; // as it is drawn
constexpr const char *kVersion = "1";     // one more at any change of the drawing or its table: all are made again
constexpr std::size_t kBytes = static_cast<std::size_t>(kShown) * kShown * 4;

// LOCAL, lifetime: process. The thread and what it and the game's thread share, under the lock.
struct Maker {
    std::mutex                   lock;
    std::condition_variable_any  changed;
    std::deque<std::string>      wanted; // asked for, not looked at yet
    std::set<std::string>        asked;  // each once a run
    std::map<std::string, Image> made;
    bool                         begun = false;
    std::jthread                 thread;
};
Maker g_maker;

// The disc the data was made from, as its data.json names the image: its own first digits.
std::string DiscName(const fs::path &data_json) {
    std::ifstream     in(data_json, std::ios::binary);
    const auto        doc = nlohmann::json::parse(in, nullptr, false);
    const std::string image = doc.is_object() && doc.contains("source_sha256") && doc["source_sha256"].is_string() ? doc["source_sha256"].get<std::string>() : "";
    const bool        named = image.size() == 64 && image.find_first_not_of("0123456789abcdef") == std::string::npos;
    return named ? image.substr(0, 12) : "unknown";
}

// Half as wide, its corners off: the round's edge a pixel soft.
Image Shown(const std::vector<std::uint8_t> &drawn) {
    Image out{kShown, kShown, std::vector<std::uint8_t>(kBytes)};
    for (int y = 0; y < kShown; ++y) {
        for (int x = 0; x < kShown; ++x) {
            std::uint8_t *to = out.rgba.data() + (y * kShown + x) * 4;
            for (int c = 0; c < 3; ++c) {
                const std::uint8_t *from = drawn.data() + (y * 2 * kSide + x * 2) * 4 + c;
                to[c] = static_cast<std::uint8_t>((from[0] + from[4] + from[kSide * 4] + from[kSide * 4 + 4] + 2) / 4);
            }
            const double middle = (kShown - 1) / 2.0, away = std::hypot(x - middle, y - middle);
            to[3] = static_cast<std::uint8_t>(std::lround(std::clamp(kShown / 2.0 - away, 0.0, 1.0) * 255));
        }
    }
    return out;
}

// A kept face, or none: not there, or not a whole one.
std::optional<Image> Read(const fs::path &path) {
    std::error_code error;
    if (fs::file_size(path, error) != kBytes || error) {
        return std::nullopt;
    }
    Image         image{kShown, kShown, std::vector<std::uint8_t>(kBytes)};
    std::ifstream in(path, std::ios::binary);
    in.read(reinterpret_cast<char *>(image.rgba.data()), static_cast<std::streamsize>(kBytes));
    return in ? std::optional<Image>(std::move(image)) : std::nullopt;
}

// (Two copies of the game on one PC may make one face at once: each writes a file of its own name.)
void Keep(const fs::path &path, const Image &image) {
    fs::path part = path;
    part += "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".part";
    std::ofstream out(part, std::ios::binary);
    out.write(reinterpret_cast<const char *>(image.rgba.data()), static_cast<std::streamsize>(image.rgba.size()));
    out.close();
    std::error_code error;
    if (out) {
        fs::rename(part, path, error);
    }
    if (!out || error) {
        std::error_code gone;
        fs::remove(part, gone);
        LogLine("faces: %s is not kept\n", path.filename().string().c_str());
    }
}

// On the thread: each face asked for, from its file or drawn from the disc's own data (no pack's: it does not change while the game runs).
void Work(const std::shared_ptr<const vfs::Mount> &data, const fs::path &data_json, const fs::path &beside, const std::stop_token &stop) {
    const fs::path  folder = beside / (DiscName(data_json) + "-" + kVersion);
    std::error_code error;
    fs::create_directories(folder, error);
    LogLine("faces: kept in monster_faces\\%s%s\n", folder.filename().string().c_str(), error ? ", which cannot be made" : "");
    Source source;
    source.read = [&](const std::string &path, std::vector<std::uint8_t> &bytes) {
        const vfs::Ref file = vfs::Find(data, path);
        return file && datapacks::ReadFileBytes(file, bytes);
    };
    source.picture = [](const std::vector<std::uint8_t> &png, Image &image) {
        std::string why;
        return datapacks::DecodePng(png, image.width, image.height, image.rgba, why);
    };
    source.stop = [&] { return stop.stop_requested(); };
    for (;;) {
        std::string model;
        {
            std::unique_lock<std::mutex> held(g_maker.lock);
            if (!g_maker.changed.wait(held, stop, [] { return !g_maker.wanted.empty(); })) {
                return;
            }
            model = std::move(g_maker.wanted.front());
            g_maker.wanted.pop_front();
        }
        const fs::path       path = folder / PathsFromUtf8(model + ".rgba");
        std::optional<Image> image = Read(path);
        if (!image) {
            const auto began = std::chrono::steady_clock::now();
            const Face face = Draw(source, model, kSide);
            if (face.stopped) {
                return;
            }
            if (!face.error.empty()) {
                LogLine("faces: %s not drawn: %s\n", model.c_str(), face.error.c_str());
                continue;
            }
            image = Shown(face.image.rgba);
            Keep(path, *image);
            LogLine("faces: %s drawn in %.0f ms on its own thread\n", model.c_str(),
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        }
        const std::lock_guard<std::mutex> held(g_maker.lock);
        g_maker.made.insert_or_assign(model, std::move(*image));
    }
}

} // namespace

std::optional<Image> Of(const std::string &model) {
    const std::lock_guard<std::mutex> held(g_maker.lock);
    if (const auto made = g_maker.made.find(model); made != g_maker.made.end()) {
        return made->second;
    }
    if (datapacks::Base() == nullptr || !g_maker.asked.insert(model).second) {
        return std::nullopt;
    }
    g_maker.wanted.push_back(model);
    g_maker.changed.notify_all();
    if (!g_maker.begun) {
        g_maker.begun = true;
        // (registered while the game runs, so the thread has ended before the port's own tables go at the process's end: picture_files.cpp)
        std::atexit([] { g_maker.thread = std::jthread(); });
        g_maker.thread = std::jthread([data = datapacks::Base(), json = datapacks::Root().parent_path() / "data.json",
                                       beside = (PathsSaveRoot() / ".." / "monster_faces").lexically_normal()](const std::stop_token &stop) {
            try {
                Work(data, json, beside, stop);
            } catch (const std::exception &fault) { // (no memory, a disk that is gone: the game goes on without them)
                LogLine("faces: the making ended: %s\n", fault.what());
            }
        });
    }
    return std::nullopt;
}

} // namespace coop::faces
