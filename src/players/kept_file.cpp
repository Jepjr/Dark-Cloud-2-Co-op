// kept_file.cpp: see kept_file.hpp. Jep, 2026-12-23.
#include "coop/players/kept_file.hpp"

#include <chrono>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/file_move.hpp"
#include "coop/players/game_api.hpp"

namespace coop::kept {
namespace {

enum class Why { kNotRead, kAnother };
// LOCAL, lifetime: process. The files a write must not go over: those whose last load left them out though they were there, and those of another
// save (this PC's own disk; never read by play).
std::map<std::filesystem::path, Why> g_not_read;

std::filesystem::path Key(const std::filesystem::path &path) {
    return path.lexically_normal();
}
std::string NameOf(const std::filesystem::path &path) {
    return path.filename().string();
}

Found TryRead(const std::filesystem::path &path, std::uintmax_t most, std::vector<unsigned char> &bytes, Patience &patience) {
    do {
        bytes.clear();
        std::error_code error;
        if (std::filesystem::status(path, error).type() == std::filesystem::file_type::not_found) {
            return Found::kNone;
        }
        const auto size = std::filesystem::file_size(path, error);
        if (error) {
            continue;
        }
        if (size > most) {
            return Found::kUnread;
        }
        bytes.resize(static_cast<std::size_t>(size));
        std::ifstream file(path, std::ios::binary);
        if (file && (bytes.empty() || file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())))) {
            return Found::kRead;
        }
    } while (patience.Nap());
    bytes.clear();
    return Found::kUnread;
}

// "<save>.new-bags" for "<save>.coop-bags": no longer than that one, as the room a folder of saves is given (lobby seat_saves.cpp FileRoom) is
// counted from it; and no name a load or the save list reads.
std::filesystem::path MadeName(const std::filesystem::path &path) {
    std::string ending = path.extension().string();
    ending = ending.starts_with(".coop-") ? ".new-" + ending.substr(6) : ending + ".new";
    std::filesystem::path made = path;
    made.replace_extension();
    made += ending;
    return made;
}

// To the first free name of the path's: "<path><ending>", then "<path><ending>.1", ...
std::optional<std::filesystem::path> ToFree(const std::filesystem::path &from, const std::filesystem::path &path, const std::string &ending, Patience &patience) {
    for (int number = 0;;) {
        std::filesystem::path aside = path;
        aside += number == 0 ? ending : ending + "." + std::to_string(number);
        const Moved moved = MoveToFree(from, aside);
        if (moved == Moved::kYes) {
            return aside;
        }
        if (moved == Moved::kTaken) {
            ++number;
        } else if (!patience.Nap()) {
            return std::nullopt;
        }
    }
}

// A file with those bytes beside the one that is there, which stays: whole and on the disk before it has its name.
std::optional<std::filesystem::path> Copy(const std::filesystem::path &path, const std::vector<unsigned char> &bytes, Patience &patience) {
    const std::filesystem::path made = MadeName(path);
    if (FilesWrite(made, bytes.data(), bytes.size(), true) != FilesResult::kWritten) {
        return std::nullopt;
    }
    std::optional<std::filesystem::path> copy = ToFree(made, path, ".other", patience);
    if (!copy) {
        std::error_code error;
        std::filesystem::remove(made, error); // (our own of a moment ago)
    }
    return copy;
}

} // namespace

bool Patience::Nap() {
    if (naps_ == 0) {
        return false;
    }
    --naps_;
    std::this_thread::sleep_for(std::chrono::milliseconds(ms_));
    return true;
}

Found Read(const std::filesystem::path &path, std::uintmax_t most, std::vector<unsigned char> &bytes, Patience &patience) {
    g_not_read.erase(Key(path));
    const Found found = TryRead(path, most, bytes, patience);
    if (found == Found::kUnread) {
        NotRead(path);
    }
    return found;
}

Found Look(const std::filesystem::path &path, std::uintmax_t most, std::vector<unsigned char> &bytes, Patience &patience) {
    return TryRead(path, most, bytes, patience);
}

void NotRead(const std::filesystem::path &path) {
    if (g_not_read.emplace(Key(path), Why::kNotRead).second) {
        coop::LogLine("players: %s is there and was not read whole (cut short, a newer build's, another save's, or in use): this game goes on without what is left out, and the file is put aside before the next save there\n",
                      NameOf(path).c_str());
    }
}

void Another(const std::filesystem::path &path) {
    g_not_read.emplace(Key(path), Why::kAnother);
}

bool PutBackBytes(const std::filesystem::path &path, bool was, const std::vector<unsigned char> &bytes, Patience &patience) {
    do {
        std::error_code error;
        if (was ? FilesWrite(path, bytes.data(), bytes.size(), true) == FilesResult::kWritten : (std::filesystem::remove(path, error), !error)) {
            return true;
        }
    } while (patience.Nap());
    coop::LogLine("players: %s could NOT be put back: the save there is part old, part new\n", NameOf(path).c_str());
    return false;
}

bool Together::Lock(Patience &patience) {
    std::filesystem::path name = save_;
    name += ".new-lock";
    do {
        lock_ = LockFile(name);
    } while (!lock_ && patience.Nap());
    if (!lock_) {
        coop::LogLine("players: %s: another copy of the game is at this save, or its folder cannot be written: not saved\n", NameOf(save_).c_str());
    }
    return lock_ != nullptr;
}

bool Together::Stage(const std::filesystem::path &path, std::uintmax_t most, bool (*whole)(const std::vector<unsigned char> &bytes),
                     const std::vector<unsigned char> &bytes, Said said, Patience &patience) {
    File file;
    file.path = path;
    file.made = MadeName(path);
    file.is = !bytes.empty();
    file.said = std::move(said);
    const Found found = TryRead(path, most, file.old, patience);
    file.was = found != Found::kNone;
    if (!file.is && !file.was) {
        g_not_read.erase(Key(path));
        return true; // (none there, and none to be)
    }
    const auto marked = g_not_read.find(Key(path));
    const bool good = found == Found::kRead && whole(file.old);
    const bool another = file.was && marked != g_not_read.end() && marked->second == Why::kAnother && !(found == Found::kRead && !good);
    file.unread = file.was && !another && (!good || marked != g_not_read.end());
    if (SwitchOn(TestSwitch::kUnreadWrittenOver)) { // (the twin: written over, as before)
        file.unread = false;
    } else if (another) { // (a good file: it stays in its place until the new one is there in one step, so a cut leaves one of the two)
        file.copy = found == Found::kRead ? Copy(path, file.old, patience) : std::nullopt;
        if (!file.copy) {
            coop::LogLine("players: %s is another save's and cannot be kept beside now (in use, or a full disk?): left as it is, nothing is written there; the next save tries again\n",
                          NameOf(path).c_str());
            return SwitchOn(TestSwitch::kSaveSlotDirect);
        }
    }
    bool ready = Replaceable(path);
    while (!ready && patience.Nap()) {
        ready = Replaceable(path);
    }
    ready = ready && (!file.is || FilesWrite(file.made, bytes.data(), bytes.size(), true) == FilesResult::kWritten);
    files_.push_back(std::move(file));
    if (!ready) {
        coop::LogLine("players: %s cannot be %s now (in use, or a full disk?): what is there is left as it is; the next save tries again\n", NameOf(path).c_str(),
                      bytes.empty() ? "removed" : "written");
    }
    if (!SwitchOn(TestSwitch::kSaveSlotDirect)) {
        return ready;
    }
    File &one = files_.back(); // (the twin: this file alone, and the save goes on whatever came of it)
    if (ready && Move(one, patience)) {
        Made(one, true);
    } else {
        Patience back = Patience::OfPutBack();
        Back(one, back);
        Made(one, false);
    }
    files_.pop_back();
    return true;
}

// Only the move is tried again: what is written is on the disk.
bool Together::Move(File &file, Patience &patience) {
    if (file.unread) {
        file.aside = ToFree(file.path, file.path, ".unread", patience);
        if (!file.aside) {
            coop::LogLine("players: %s was not read and cannot be kept beside now (in use?): left as it is, nothing is written there; the next save tries again\n",
                          NameOf(file.path).c_str());
            return false;
        }
    }
    do {
        std::error_code error;
        // (one that was not there: never over a file another program made there since)
        if (!file.is ? (file.aside || (std::filesystem::remove(file.path, error), !error)) : file.was && !file.aside ? MoveOver(file.made, file.path) : MoveToFree(file.made, file.path) == Moved::kYes) {
            file.moved = true;
            return true;
        }
    } while (patience.Nap());
    coop::LogLine("players: %s cannot be %s now (in use?): the next save tries again\n", NameOf(file.path).c_str(), file.is ? "replaced" : "removed");
    return false;
}

bool Together::Swap(Patience &patience) {
    for (File &file : files_) {
        if (!Move(file, patience)) {
            return false;
        }
    }
    return true;
}

// The file as it was before its Stage. What was put aside or copied goes back by a move, which needs no room on the disk.
void Together::Back(File &file, Patience &patience) {
    std::error_code error;
    if (file.aside || (file.moved && file.copy)) {
        const std::filesystem::path &from = file.aside ? *file.aside : *file.copy;
        bool                         back = MoveOver(from, file.path);
        while (!back && patience.Nap()) {
            back = MoveOver(from, file.path);
        }
        coop::LogLine("players: %s %s\n", NameOf(file.path).c_str(), back ? "is back under its own name" : "could NOT be put back: it is kept beside");
        if (file.aside && back) { // (a load finds it there, and the next save puts it aside again)
            g_not_read.emplace(Key(file.path), Why::kNotRead);
        }
    } else if (file.moved) {
        PutBackBytes(file.path, file.was, file.old, patience);
    } else if (file.copy) { // (what it is of is in its place still, and marked: the next save makes the copy again)
        std::filesystem::remove(*file.copy, error); // (our own of a moment ago)
    }
}

void Together::PutBack(Patience &patience) {
    for (const File &file : files_) { // (first: a full disk has their room for what goes back)
        std::error_code error;
        std::filesystem::remove(file.made, error); // (our own of a moment ago)
    }
    for (std::size_t i = files_.size(); i-- > 0;) {
        Back(files_[i], patience);
    }
    for (const File &file : files_) {
        Made(file, false);
    }
    files_.clear();
    lock_.reset();
}

void Together::Keep() {
    for (const File &file : files_) {
        Made(file, true);
    }
    files_.clear();
    lock_.reset();
}

void Together::Made(const File &file, bool saved) {
    if (saved) {
        g_not_read.erase(Key(file.path));
        if (file.aside || file.copy) {
            coop::LogLine("players: %s %s: kept as %s\n", NameOf(file.path).c_str(), file.copy ? "was another save's" : "was not read",
                          NameOf(file.copy ? *file.copy : *file.aside).c_str());
        }
    } else {
        std::error_code error;
        std::filesystem::remove(file.made, error); // (our own of a moment ago)
    }
    if (!file.said.after.empty()) {
        coop::LogLine("%s%s%s\n", file.said.before.c_str(), saved ? "saved" : "NOT saved", file.said.after.c_str());
    } else if (saved && !file.said.before.empty()) {
        coop::LogLine("%s\n", file.said.before.c_str());
    }
}

} // namespace coop::kept
