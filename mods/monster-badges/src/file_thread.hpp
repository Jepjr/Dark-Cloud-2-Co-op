// file_thread.hpp: the badges' file on the disk, written by a thread of its own: a busy disk holds no frame of the game's. Jep, 2026-12-26.
// (The first Dark Cloud's co-op, DCO-1001: a slow disk stopped the game at each write.)
// What is there and was not read is never written over: it is put aside first, "<file>.unread" (then ".unread.1", ...). A file of another
// playthrough is kept as a copy, "<file>.other". Where that cannot be done nothing is written, and the log says so.
#pragma once

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace badges {

class FileThread {
public:
    using Bytes = std::vector<unsigned char>;
    struct Uses {
        // The bytes in the file's place in one step, whole and on the disk first, or false and what was there untouched (the game's FilesWrite).
        bool (*write)(const std::filesystem::path &path, const Bytes &bytes);
        bool (*whole)(const Bytes &bytes);           // whether bytes are a file of ours
        void (*say)(const std::string &line);        // the log; called from both threads
        std::uintmax_t most;                         // no file of ours is larger
        int            tries = 40, wait_ms = 50;     // for a file another program holds
    };
    explicit FileThread(const Uses &uses);
    ~FileThread(); // (what was given is written first)
    FileThread(const FileThread &) = delete;
    FileThread &operator=(const FileThread &) = delete;

    // The save is in place: its file, soon. Returns at once.
    void Save(const std::filesystem::path &path, Bytes bytes);
    // A save is loaded: its file as the last Save left it (what is on its way is waited for: nobody plays yet).
    enum class Found { kNone, kRead, kHeld }; // (kHeld: there, and no bytes to be had)
    Found Read(const std::filesystem::path &path, Bytes &bytes);
    // What a load made of the bytes: the file is not to be lost at the next Save there.
    void Unread(const std::filesystem::path &path);
    void Another(const std::filesystem::path &path);
    // All that was given is written, or given up.
    void Wait();

private:
    enum class Keep { kNo, kUnread, kAnother };
    struct Job {
        std::filesystem::path path;
        Bytes                 bytes;
    };
    void  Run();
    void  Do(const Job &job);
    Found Look(const std::filesystem::path &path, Bytes &bytes) const;
    bool  Again(int &tried) const;
    void  Mark(const std::filesystem::path &path, Keep keep);
    Keep  Marked(const std::filesystem::path &path); // (and no more marked)

    const Uses                            uses_;
    std::mutex                            mutex_;
    std::condition_variable               turn_;
    std::deque<Job>                       jobs_; // (the one being done stays first until it is done)
    std::map<std::filesystem::path, Keep> keep_;
    bool                                  ends_ = false;
    std::thread                           thread_; // (last: it uses the others)
};

} // namespace badges
