// file_thread.cpp: see file_thread.hpp. Jep, 2026-12-26.
#include "mods/monster-badges/file_thread.hpp"

#include <chrono>
#include <fstream>
#include <system_error>
#include <utility>

#include "mods/monster-badges/twins.hpp"

namespace badges {
namespace fs = std::filesystem;
namespace {

fs::path FreeName(const fs::path &path, const char *ending) {
    for (int number = 0;; ++number) {
        fs::path        free = path;
        std::error_code error;
        free += number == 0 ? std::string(ending) : ending + ("." + std::to_string(number));
        if (fs::symlink_status(free, error).type() == fs::file_type::not_found) {
            return free;
        }
    }
}

std::string NameOf(const fs::path &path) {
    const std::u8string name = path.filename().u8string();
    return {name.begin(), name.end()};
}

} // namespace

FileThread::FileThread(const Uses &uses) : uses_(uses), thread_([this] { Run(); }) {}

FileThread::~FileThread() {
    {
        const std::lock_guard lock(mutex_);
        ends_ = true;
    }
    turn_.notify_all();
    thread_.join();
}

void FileThread::Mark(const fs::path &path, Keep keep) {
    const std::lock_guard lock(mutex_);
    keep_[path.lexically_normal()] = keep;
}

FileThread::Keep FileThread::Marked(const fs::path &path) {
    const std::lock_guard lock(mutex_);
    const auto            marked = keep_.extract(path.lexically_normal());
    return marked.empty() ? Keep::kNo : marked.mapped();
}

void FileThread::Unread(const fs::path &path) {
    Mark(path, Keep::kUnread);
}

void FileThread::Another(const fs::path &path) {
    Mark(path, Keep::kAnother);
}

void FileThread::Save(const fs::path &path, Bytes bytes) {
    {
        const std::lock_guard lock(mutex_);
        jobs_.push_back({path, std::move(bytes)});
    }
    turn_.notify_all();
}

void FileThread::Wait() {
    std::unique_lock lock(mutex_);
    turn_.wait(lock, [this] { return jobs_.empty(); });
}

void FileThread::Run() {
    std::unique_lock lock(mutex_);
    for (;;) {
        turn_.wait(lock, [this] { return ends_ || !jobs_.empty(); });
        if (jobs_.empty()) {
            return;
        }
        const Job job = jobs_.front();
        lock.unlock();
        Do(job);
        lock.lock();
        jobs_.pop_front();
        turn_.notify_all();
    }
}

bool FileThread::Again(int &tried) const {
    if (++tried >= uses_.tries) {
        return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(uses_.wait_ms));
    return true;
}

FileThread::Found FileThread::Look(const fs::path &path, Bytes &bytes) const {
    int tried = 0;
    do {
        std::error_code error;
        bytes.clear();
        if (fs::status(path, error).type() == fs::file_type::not_found) {
            return Found::kNone;
        }
        const std::uintmax_t size = fs::file_size(path, error);
        if (error) {
            continue;
        }
        if (size > uses_.most) {
            return Found::kHeld;
        }
        bytes.resize(static_cast<std::size_t>(size));
        std::ifstream file(path, std::ios::binary);
        if (file && (size == 0 || file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(size)))) {
            return Found::kRead;
        }
    } while (Again(tried));
    bytes.clear();
    return Found::kHeld;
}

FileThread::Found FileThread::Read(const fs::path &path, Bytes &bytes) {
    if (!TwinOn(Twin::kLoadDoesNotWait)) {
        Wait();
    }
    const Found found = Look(path, bytes);
    Mark(path, found == Found::kHeld ? Keep::kUnread : Keep::kNo);
    return found;
}

void FileThread::Do(const Job &job) {
    const std::string name = NameOf(job.path);
    const Keep        keep = Marked(job.path); // (asked now, not at the Save: the job before this one may have left the file unkept)
    fs::path          aside;
    std::error_code   error;
    Bytes             there;
    const Found       found = Look(job.path, there);
    const bool        whole = found == Found::kRead && uses_.whole(there);
    if (found != Found::kNone && !(whole && keep == Keep::kNo) && !TwinOn(Twin::kUnreadWrittenOver)) {
        const bool copy = whole && keep == Keep::kAnother; // (a good file stays in its place until the new one is there)
        aside = FreeName(job.path, copy ? ".other" : ".unread");
        bool kept = false;
        int  tried = 0;
        do {
            if (copy) {
                kept = uses_.write(aside, there);
            } else {
                fs::rename(job.path, aside, error);
                kept = !error;
            }
        } while (!kept && Again(tried));
        if (!kept) {
            uses_.say(name + " is there and not this playthrough's to write over, and cannot be kept beside (in use, or a full disk?): nothing is written, the next save tries again");
            Mark(job.path, keep == Keep::kAnother ? Keep::kAnother : Keep::kUnread);
            return;
        }
        uses_.say(name + (copy ? " was another playthrough's: kept as " : " was not read: kept as ") + NameOf(aside));
        if (copy) {
            aside.clear();
        }
    }
    int tried = 0;
    do {
        if (uses_.write(job.path, job.bytes)) {
            return;
        }
    } while (Again(tried));
    if (!aside.empty()) { // (back under its own name; the next save puts it aside again)
        fs::rename(aside, job.path, error);
        Mark(job.path, Keep::kUnread);
    }
    uses_.say(name + " cannot be written (in use, or a full disk?): the badges are not in this save; the next save tries again");
}

} // namespace badges
