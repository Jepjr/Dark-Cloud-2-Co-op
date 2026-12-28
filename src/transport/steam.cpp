// steam.cpp: a copy's side of its Steam helper (steam.hpp). Jep, 2026-12-09. The system's calls are declared here by hand,
// as socket.cpp's are (the port's own headers and the system's do not go together). Windows only, as socket.cpp.
#include "coop/transport/steam.hpp"
#include "coop/core/log_line.hpp"
#include "coop/transport/socket.hpp"

#include <chrono>
#include <cstdio>
#include <utility>

#if !defined(_WIN32)
#error "transport/steam.cpp: the helper process calls of this system are not written yet (Windows only)"
#endif

extern "C" {
struct CoopSecurityAttributes { // (SECURITY_ATTRIBUTES's layout)
    unsigned long length;
    void         *descriptor;
    int           inherit;
};
struct CoopStartupInfo { // (STARTUPINFOEXW's layout: STARTUPINFOW, then the attribute list)
    unsigned long  cb;
    wchar_t       *reserved, *desktop, *title;
    unsigned long  x, y, x_size, y_size, x_chars, y_chars, fill, flags;
    unsigned short show, reserved2_size;
    unsigned char *reserved2;
    void          *std_in, *std_out, *std_err;
    void          *attributes;
};
struct CoopProcessInfo { // (PROCESS_INFORMATION's layout)
    void         *process, *thread;
    unsigned long process_id, thread_id;
};
__declspec(dllimport) int __stdcall CreatePipe(void **read, void **write, CoopSecurityAttributes *attributes, unsigned long size);
__declspec(dllimport) int __stdcall SetHandleInformation(void *object, unsigned long mask, unsigned long flags);
__declspec(dllimport) int __stdcall InitializeProcThreadAttributeList(void *list, unsigned long count, unsigned long flags, std::size_t *size);
__declspec(dllimport) int __stdcall UpdateProcThreadAttribute(void *list, unsigned long flags, std::uintptr_t attribute, void *value, std::size_t size,
                                                              void *previous, std::size_t *returned);
__declspec(dllimport) void __stdcall DeleteProcThreadAttributeList(void *list);
__declspec(dllimport) int __stdcall CreateProcessW(const wchar_t *application, wchar_t *command, void *process_attributes, void *thread_attributes,
                                                   int inherit, unsigned long flags, void *environment, const wchar_t *folder, CoopStartupInfo *start,
                                                   CoopProcessInfo *info);
__declspec(dllimport) int __stdcall ReadFile(void *file, void *data, unsigned long size, unsigned long *read, void *overlapped);
__declspec(dllimport) int __stdcall WriteFile(void *file, const void *data, unsigned long size, unsigned long *written, void *overlapped);
__declspec(dllimport) int __stdcall CloseHandle(void *object);
__declspec(dllimport) unsigned long __stdcall WaitForSingleObject(void *object, unsigned long ms);
__declspec(dllimport) int __stdcall TerminateProcess(void *process, unsigned int code);
__declspec(dllimport) unsigned long __stdcall GetModuleFileNameW(void *module, wchar_t *name, unsigned long size);
__declspec(dllimport) int __stdcall MultiByteToWideChar(unsigned int page, unsigned long flags, const char *text, int size, wchar_t *out, int out_size);
__declspec(dllimport) unsigned long __stdcall GetLastError();
__declspec(dllimport) unsigned long __stdcall GetFileAttributesW(const wchar_t *name);
}

namespace coop::transport {
namespace {

constexpr unsigned long  kInheritFlag = 1;                 // HANDLE_FLAG_INHERIT
constexpr unsigned long  kExtendedStartup = 0x00080000;    // EXTENDED_STARTUPINFO_PRESENT
constexpr unsigned long  kNoWindow = 0x08000000;           // CREATE_NO_WINDOW
constexpr unsigned long  kUseStdHandles = 0x00000100;      // STARTF_USESTDHANDLES
constexpr std::uintptr_t kHandleList = 0x00020002;         // PROC_THREAD_ATTRIBUTE_HANDLE_LIST
constexpr unsigned long  kPipeRoom = 1u << 20;             // each pipe's buffer: a burst of datagrams between two reads
constexpr unsigned long  kNoFile = 0xFFFFFFFFul;           // INVALID_FILE_ATTRIBUTES
constexpr unsigned long  kTimedOut = 0x102;                // WAIT_TIMEOUT

std::wstring Wide(const std::string &text) {
    if (text.empty()) {
        return std::wstring();
    }
    std::wstring wide(text.size() + 1, L'\0');
    const int    n = MultiByteToWideChar(65001, 0, text.c_str(), -1, wide.data(), static_cast<int>(wide.size()));
    wide.resize(n > 0 ? static_cast<std::size_t>(n - 1) : 0);
    return wide;
}

// CONST. What a code over Steam starts with (DC1 NatSteamTick's).
constexpr char kCodeWord[] = "DCNAT ";

// The code in a Steam user's message, "" when it is none: the word, then letters, digits and a hyphen, no more than a code has.
std::string CodeOf(const std::vector<unsigned char> &bytes) {
    const std::string text(bytes.begin(), bytes.end());
    const std::size_t word = sizeof kCodeWord - 1;
    if (text.rfind(kCodeWord, 0) != 0 || text.size() == word || text.size() > word + SteamHelper::kCodeMost) {
        return std::string();
    }
    const std::string code = text.substr(word);
    for (const char c : code) {
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == '-')) {
            return std::string();
        }
    }
    return code;
}

std::wstring BesideThisExe(const wchar_t *name) {
    wchar_t       here[1024];
    unsigned long size = GetModuleFileNameW(nullptr, here, 1024);
    if (size == 0 || size >= 1024) {
        return std::wstring();
    }
    while (size > 0 && here[size - 1] != L'\\' && here[size - 1] != L'/') {
        --size;
    }
    return std::wstring(here, size) + name;
}

} // namespace

bool MayUseSteam(const SteamOptions &options) {
    return !options.helper.empty() || MayAskOutside("steam");
}

std::wstring SteamHelperPath(const SteamOptions &options) {
    return options.helper.empty() ? BesideThisExe(L"dc2steam.exe") : Wide(options.helper);
}

std::wstring SteamApiPath(const SteamOptions &options) {
    if (!options.api.empty()) {
        return Wide(options.api);
    }
    std::wstring at = SteamHelperPath(options);
    while (!at.empty() && at.back() != L'\\' && at.back() != L'/') {
        at.pop_back();
    }
    return at.empty() ? std::wstring() : at + L"steam_api64.dll";
}

std::unique_ptr<SteamHelper> SteamHelper::Start(const SteamOptions &options, std::string *why) {
    const auto fail = [&](const std::string &what) {
        if (why != nullptr) {
            *why = what;
        }
        coop::LogLine("steam: %s\n", what.c_str());
        return std::unique_ptr<SteamHelper>();
    };
    if (!MayUseSteam(options)) {
        return fail("Steam: a test's copy never uses it");
    }
    const std::wstring path = SteamHelperPath(options);
    if (path.empty() || GetFileAttributesW(path.c_str()) == kNoFile) {
        return fail("Steam: the Steam helper (dc2steam.exe) is missing beside the game");
    }
    // Two pipes, every end this process's alone; the helper's two ends made inheritable for the CreateProcess below only.
    CoopSecurityAttributes own{sizeof(CoopSecurityAttributes), nullptr, 0};
    void *helper_reads = nullptr, *to_helper = nullptr, *from_helper = nullptr, *helper_writes = nullptr;
    if (!CreatePipe(&helper_reads, &to_helper, &own, kPipeRoom)) {
        return fail("Steam: no pipe for the Steam helper (error " + std::to_string(GetLastError()) + ")");
    }
    if (!CreatePipe(&from_helper, &helper_writes, &own, kPipeRoom)) {
        CloseHandle(helper_reads);
        CloseHandle(to_helper);
        return fail("Steam: no pipe for the Steam helper (error " + std::to_string(GetLastError()) + ")");
    }
    SetHandleInformation(helper_reads, kInheritFlag, kInheritFlag);
    SetHandleInformation(helper_writes, kInheritFlag, kInheritFlag);

    std::wstring line = L"\"" + path + L"\"" + (options.script.empty() ? std::wstring() : L" \"" + Wide(options.script) + L"\"") + L" --pipes";
    if (!options.api.empty()) {
        line += L" --api \"" + Wide(options.api) + L"\"";
    }
    // Only these two handles go to the helper: its standard input and output (no error handle: its log lines, and the Steam
    // library's, come back as kLog frames).
    void       *inherited[2] = {helper_reads, helper_writes};
    std::size_t list_size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &list_size);
    std::vector<unsigned char> list(list_size);
    CoopStartupInfo            start{};
    start.cb = sizeof start;
    start.flags = kUseStdHandles;
    start.std_in = helper_reads;
    start.std_out = helper_writes;
    start.attributes = list.data();
    CoopProcessInfo info{};
    const bool      listed = InitializeProcThreadAttributeList(list.data(), 1, 0, &list_size) &&
                        UpdateProcThreadAttribute(list.data(), 0, kHandleList, inherited, sizeof inherited, nullptr, nullptr);
    const bool started = listed && CreateProcessW(path.c_str(), line.data(), nullptr, nullptr, 1, kExtendedStartup | kNoWindow, nullptr, nullptr, &start, &info);
    const unsigned long error = GetLastError();
    if (listed) {
        DeleteProcThreadAttributeList(list.data());
    }
    CloseHandle(helper_reads); // (the helper's own copies are its; these must go, or its end of the pipe never comes)
    CloseHandle(helper_writes);
    if (!started) {
        CloseHandle(to_helper);
        CloseHandle(from_helper);
        return fail("Steam: the Steam helper would not start (error " + std::to_string(error) + ")");
    }
    CloseHandle(info.thread);

    std::unique_ptr<SteamHelper> h(new SteamHelper());
    h->process_ = info.process;
    h->pid_ = info.process_id;
    h->to_helper_ = to_helper;
    h->from_helper_ = from_helper;
    h->state_.status = "Steam: starting";
    coop::LogLine("steam: helper started (pid %lu)\n", h->pid_);
    h->reader_ = std::thread(&SteamHelper::ReadLoop, h.get());
    h->writer_ = std::thread(&SteamHelper::WriteLoop, h.get());
    return h;
}

SteamHelper::~SteamHelper() {
    Queue(wire::pipe::BuildText(wire::pipe::PipeKind::kQuit, "the game ended Steam"));
    {
        std::lock_guard<std::mutex> hold(lock_);
        closing_ = true; // (the writer sends what is queued, the quit last, then closes the pipe: the helper's end of it)
    }
    wake_.notify_all();
    if (WaitForSingleObject(process_, kQuitMs) == kTimedOut) {
        TerminateProcess(process_, 1);
        WaitForSingleObject(process_, kQuitMs);
        coop::LogLine("steam: helper (pid %lu) ended: it had not quit within %d ms\n", pid_, kQuitMs);
    } else {
        coop::LogLine("steam: helper (pid %lu) exited\n", pid_);
    }
    writer_.join(); // (a write under way fails once the helper is gone)
    reader_.join(); // (the read ends with the helper's end of its pipe)
    CloseHandle(from_helper_);
    CloseHandle(process_);
}

bool SteamHelper::running() const {
    return running_.load();
}

std::string SteamHelper::ended() const {
    std::lock_guard<std::mutex> hold(lock_);
    return ended_;
}

bool SteamHelper::answered() const {
    std::lock_guard<std::mutex> hold(lock_);
    return answered_;
}

wire::pipe::State SteamHelper::state() const {
    std::lock_guard<std::mutex> hold(lock_);
    return state_;
}

wire::pipe::Friends SteamHelper::friends() const {
    std::lock_guard<std::mutex> hold(lock_);
    return friends_;
}

int SteamHelper::SessionState(std::uint64_t id) const {
    std::lock_guard<std::mutex> hold(lock_);
    const auto                  it = sessions_.find(id);
    return it != sessions_.end() ? it->second : -1;
}

SteamHelper::Counts SteamHelper::counts() const {
    std::lock_guard<std::mutex> hold(lock_);
    return counts_;
}

void SteamHelper::Listen(bool on, const std::string &tag) {
    Queue(wire::pipe::BuildToggle(wire::pipe::PipeKind::kListen, {on, tag}));
}

void SteamHelper::ListFriends(bool on, const std::string &tag) {
    Queue(wire::pipe::BuildToggle(wire::pipe::PipeKind::kListFriends, {on, tag}));
}

void SteamHelper::Pick(std::uint64_t lobby, const std::string &tag) {
    Queue(wire::pipe::BuildPick({lobby, tag}));
}

void SteamHelper::LobbySet(const std::string &key, const std::string &value) {
    Queue(wire::pipe::BuildLobbySet({key, value}));
}

void SteamHelper::CloseSession(std::uint64_t id) {
    Queue(wire::pipe::BuildId(wire::pipe::PipeKind::kCloseSession, id));
}

void SteamHelper::SendCode(std::uint64_t to, const std::string &code) {
    const std::string text = kCodeWord + code;
    Queue(wire::pipe::BuildSend({to, std::vector<unsigned char>(text.begin(), text.end())}));
}

std::vector<std::string> SteamHelper::TakeCodes() {
    std::lock_guard<std::mutex> hold(lock_);
    return std::exchange(codes_, {});
}

bool SteamHelper::Send(std::uint64_t to, const wire::Datagram &datagram, wire::SenderKey key) {
    const unsigned char *bytes = datagram.bytes(key);
    wire::pipe::Send     m{to, std::vector<unsigned char>(bytes, bytes + datagram.size())};
    std::optional<std::vector<unsigned char>> frame = wire::pipe::BuildSend(m);
    std::lock_guard<std::mutex>               hold(lock_);
    if (!frame || !running_.load() || closing_ || out_bytes_ + frame->size() > kOutMax) {
        ++counts_.dropped;
        return false;
    }
    ++counts_.sent;
    out_bytes_ += frame->size();
    out_.push_back(std::move(*frame));
    wake_.notify_one();
    return true;
}

void SteamHelper::SetSink(Sink sink) {
    std::lock_guard<std::mutex> hold(sink_lock_);
    sink_ = std::move(sink);
}

// A request: queued whatever is waiting (it is small, and a dropped one would be a choice the player made, lost).
void SteamHelper::Queue(std::optional<std::vector<unsigned char>> frame) {
    std::lock_guard<std::mutex> hold(lock_);
    if (!frame) {
        coop::LogLine("steam: a request to the helper does not fit its frame: not sent\n");
        return;
    }
    if (!running_.load() || closing_) {
        return;
    }
    out_bytes_ += frame->size();
    out_.push_back(std::move(*frame));
    wake_.notify_one();
}

// The helper is no more use: why said once, in the log and to the asker. Its process is ended by the destructor.
void SteamHelper::End(const std::string &why) {
    std::lock_guard<std::mutex> hold(lock_);
    if (!ended_.empty()) {
        return;
    }
    ended_ = why;
    running_ = false;
    state_.up = false;
    state_.status = "Steam: " + why;
    wake_.notify_all();
    if (!closing_) { // (a quit the game asked for is said by the destructor)
        coop::LogLine("steam: helper (pid %lu): %s\n", pid_, why.c_str());
    }
}

// The one writer of the pipe to the helper: frames in the order queued, each whole.
void SteamHelper::WriteLoop() {
    for (;;) {
        std::vector<unsigned char> frame;
        {
            std::unique_lock<std::mutex> hold(lock_);
            wake_.wait(hold, [&] { return !out_.empty() || closing_ || !running_.load(); });
            if (out_.empty() || !running_.load()) {
                break; // (closing with nothing queued, or the helper gone)
            }
            frame = std::move(out_.front());
            out_.pop_front();
            out_bytes_ -= frame.size();
        }
        for (std::size_t at = 0; at < frame.size();) {
            unsigned long written = 0;
            if (!WriteFile(to_helper_, frame.data() + at, static_cast<unsigned long>(frame.size() - at), &written, nullptr) || written == 0) {
                End("its pipe closed (the helper exited)");
                at = frame.size();
                break;
            }
            at += written;
        }
    }
    CloseHandle(to_helper_); // (the helper reads to the end of its pipe and exits, whether or not the quit reached it)
}

// The one reader of the pipe from the helper.
void SteamHelper::ReadLoop() {
    wire::pipe::PipeStream     stream;
    std::vector<unsigned char> buffer(64u << 10);
    for (;;) {
        unsigned long got = 0;
        if (!ReadFile(from_helper_, buffer.data(), static_cast<unsigned long>(buffer.size()), &got, nullptr) || got == 0) {
            End("the helper exited");
            break;
        }
        stream.Add(buffer.data(), got);
        while (std::optional<wire::pipe::Frame> frame = stream.Next()) {
            Dispatch(*frame);
        }
        if (stream.broken()) {
            End("the helper's pipe: a frame header that does not fit (wire's refused line above)");
            TerminateProcess(process_, 1);
            break;
        }
    }
}

void SteamHelper::Dispatch(const wire::pipe::Frame &frame) {
    using wire::pipe::PipeKind;
    const auto refuse = [&](const char *what) {
        End(std::string("the helper's pipe: ") + what + " that does not fit (wire's refused line above)");
        TerminateProcess(process_, 1);
    };
    {
        std::lock_guard<std::mutex> hold(lock_);
        ++counts_.frames;
    }
    switch (frame.kind) {
    case PipeKind::kArrived: {
        const std::optional<wire::pipe::Arrived> m = wire::pipe::ReadArrived(frame);
        if (!m) {
            return refuse("a datagram");
        }
        {
            std::lock_guard<std::mutex> hold(lock_);
            ++counts_.arrived;
            if (std::string code = CodeOf(m->bytes); !code.empty()) {
                if (codes_.size() < kCodesMost) {
                    codes_.push_back(std::move(code));
                }
                return;
            }
        }
        std::lock_guard<std::mutex> hold(sink_lock_);
        if (sink_) {
            sink_(m->from, m->bytes.data(), m->bytes.size());
        }
        return;
    }
    case PipeKind::kState: {
        const std::optional<wire::pipe::State> m = wire::pipe::ReadState(frame);
        if (!m) {
            return refuse("a state");
        }
        std::lock_guard<std::mutex> hold(lock_);
        if (!answered_ || m->status != state_.status) {
            coop::LogLine("steam: %s (up %d, listen %d, join %d)\n", m->status.c_str(), m->up ? 1 : 0, m->listen, m->join);
        }
        answered_ = true;
        if (running_.load()) {
            state_ = *m;
        }
        return;
    }
    case PipeKind::kFriends: {
        const std::optional<wire::pipe::Friends> m = wire::pipe::ReadFriends(frame);
        if (!m) {
            return refuse("a friends list");
        }
        std::lock_guard<std::mutex> hold(lock_);
        friends_ = *m;
        return;
    }
    case PipeKind::kSession: {
        const std::optional<wire::pipe::Session> m = wire::pipe::ReadSession(frame);
        if (!m) {
            return refuse("a session");
        }
        coop::LogLine("steam: session with %llu: state %d%s%s\n", static_cast<unsigned long long>(m->id), m->state, m->line.empty() ? "" : ", ",
                      m->line.c_str());
        std::lock_guard<std::mutex> hold(lock_);
        sessions_[m->id] = m->state;
        return;
    }
    case PipeKind::kLog: {
        const std::optional<std::string> m = wire::pipe::ReadText(frame);
        if (!m) {
            return refuse("a log line");
        }
        coop::LogLine("steam helper: %s\n", m->c_str()); // (whole lines: never mixed letter by letter with the game's)
        return;
    }
    default:
        return refuse("a kind the game sends, not the helper,");
    }
}

} // namespace coop::transport
