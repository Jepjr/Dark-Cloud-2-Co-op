// partner_log.cpp: each copy's log on the other copies' PCs (partner_log.hpp). Jep, 2026-12-15. DC1's coop_partnerlog.cpp in its
// shape: its window, pace, resend, probe and keep rules, its sections and markers.
#include "coop/session/partner_log.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <random>
#include <string_view>
#include <system_error>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/session/offer.hpp"

namespace coop::session {
namespace {

static_assert(sizeof(std::uint32_t) + 2 * sizeof(std::uint64_t) + sizeof(std::uint16_t) + kLogPieceBytes <= wire::kMaxPayload, "a log piece is one datagram");

std::uint32_t NewRun() {
    std::random_device device;
    std::uint32_t      run = 0;
    while (run == 0) {
        run = static_cast<std::uint32_t>(device());
    }
    return run;
}

// A path as our log says it: UTF-8, whatever its letters.
std::string Said(const std::filesystem::path &path) {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

std::string Clock() {
    const std::time_t now = std::time(nullptr);
    std::tm           local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char text[32];
    return std::string(text, std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", &local));
}

// A catch-up moving by this link (offer.hpp): a piece of its anchor or its frames, or the ask of one. An ask of an offer, or of
// a head whose anchor is to come, is a catch-up that waits (minutes, in an area): it holds no log back (DC1 coop-catchupdrop).
bool CatchUpMoves(const wire::Datagram &datagram) {
    wire::Reader r = datagram.payload("an offer's word (the logs' wait)");
    (void)r.take<std::uint32_t>("offer number");
    const auto what = static_cast<OfferWhat>(r.take<std::uint8_t>("offer what"));
    return r.ok() && (what == OfferWhat::kAnchor || what == OfferWhat::kFrames);
}

} // namespace

void WriteLogPiece(wire::Writer &w, const LogPiece &piece) {
    w.put(piece.run);
    w.put(piece.base);
    w.put(piece.offset);
    w.put(static_cast<std::uint16_t>(piece.bytes.size()));
    w.bytes(piece.bytes.data(), piece.bytes.size());
}

std::optional<LogPiece> ReadLogPiece(wire::Reader &r) {
    LogPiece piece;
    piece.run = r.take<std::uint32_t>("log run");
    r.fits(piece.run != 0, "log run", 0);
    piece.base = r.take<std::uint64_t>("log base");
    piece.offset = r.take<std::uint64_t>("log offset");
    r.fits(piece.offset <= kLogMost, "log offset", static_cast<long long>(piece.offset));
    r.fits(piece.base <= piece.offset, "log base past its offset", static_cast<long long>(piece.base));
    const std::uint16_t  size = r.within(r.take<std::uint16_t>("log length"), 1, static_cast<std::int64_t>(kLogPieceBytes), "log length");
    const unsigned char *from = r.bytes(size, "log bytes");
    if (!r.done("a log piece's end") || from == nullptr) {
        return std::nullopt;
    }
    piece.bytes.assign(from, from + size);
    return piece;
}

void WriteLogAck(wire::Writer &w, const LogAck &ack) {
    w.put(ack.run);
    w.put(ack.held);
}

std::optional<LogAck> ReadLogAck(wire::Reader &r) {
    LogAck ack;
    ack.run = r.take<std::uint32_t>("log ack run");
    r.fits(ack.run != 0, "log ack run", 0);
    ack.held = r.take<std::uint64_t>("log ack held");
    r.fits(ack.held <= kLogMost + kLogPieceBytes, "log ack held", static_cast<long long>(ack.held));
    if (!r.done("a log ack's end")) {
        return std::nullopt;
    }
    return ack;
}

CopyLogs::CopyLogs(Settings settings) : settings_(std::move(settings)), run_(NewRun()) {}

CopyLogs::~CopyLogs() {
    Stop();
}

// ---- the game thread's ----

void CopyLogs::Attach(transport::Endpoint &endpoint, wire::PlayerSet own) {
    Detach();
    own_.reset();
    for (PlayerNo player : AllPlayers()) {
        if (own.Has(player) && !own_) {
            own_ = player;
        }
    }
    if (!own_) {
        return;
    }
    if (!said_) {
        said_ = true;
        if (settings_.log.empty()) {
            LogLine("partnerlog: this copy's log goes to no file: nothing to send");
        } else {
            LogLine("partnerlog: sending this copy's log (%s), run %08x", Said(settings_.log).c_str(), static_cast<unsigned>(run_));
        }
    }
    {
        std::lock_guard<std::mutex> hold(lock_);
        std::fill(std::begin(out_), std::end(out_), Outgoing{}); // (this link's copies: each from the oldest byte kept)
        linked_ = true;
        stop_ = false;
    }
    endpoint_ = &endpoint;
    endpoint.SetAnswer(transport::Endpoint::Duty::kLog, [this](const transport::Received &received) { Heard(received); });
    if (!thread_.joinable()) {
        thread_ = std::thread([this] { Run(); });
    } else {
        wake_.notify_one();
    }
}

void CopyLogs::Detach() {
    if (endpoint_ == nullptr) {
        return;
    }
    endpoint_->SetAnswer(transport::Endpoint::Duty::kLog, nullptr); // (returns after any call running: none after it)
    endpoint_ = nullptr;
    std::lock_guard<std::mutex> hold(lock_);
    linked_ = false;
}

void CopyLogs::Stop() {
    Detach();
    if (!thread_.joinable()) {
        return;
    }
    {
        std::lock_guard<std::mutex> hold(lock_);
        stop_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

void CopyLogs::Frame() {
    if (endpoint_ == nullptr) {
        return;
    }
    if (SwitchOn(TestSwitch::kLogFilesInline)) {
        Work(); // the twin: the file work on the game's thread
    }
    const long long             now = Now();
    std::lock_guard<std::mutex> hold(lock_);
    std::uint64_t               oldest = base_ + kept_.size();
    bool                        any = false;
    for (int i = 0; i < kMaxPlayers; ++i) {
        const PeerIx                link = *PeerIx::FromIndex(i);
        const transport::LinkStatus status = endpoint_->Status(link);
        if (!status.set) {
            continue;
        }
        Outgoing &to = out_[i];
        to.held = std::max(to.held, base_);
        to.next = std::max(to.next, to.held);
        any = true;
        oldest = std::min(oldest, to.held);
        // Nothing goes before its copy was heard once (a host waiting for it would send to an address nobody answers at).
        if (!to.linked && status.heard > 0) {
            to.linked = true;
            to.heard_ms = to.token_ms = now;
        }
        if (to.linked) {
            SendTo(link, to, now);
        }
    }
    if (any && oldest > base_) { // (held by every link's copy; a link never heard yet keeps its own, up to kLogKeepBytes)
        kept_.erase(0, static_cast<std::size_t>(oldest - base_));
        base_ = oldest;
    }
}

// One link's share of a frame (lock_ held): the window's next pieces, whole lines only, as its pace allows.
void CopyLogs::SendTo(PeerIx link, Outgoing &to, long long now) {
    to.tokens = std::min(to.tokens + (now - to.token_ms) * kLogPaceBytes / 1000, static_cast<long long>(kLogWindowBytes));
    to.token_ms = now;
    if (to.catch_ms >= 0 && now - to.catch_ms < kLogCatchMs) { // (a catch-up's pieces have the link to themselves, while they move)
        to.moved_ms = now;
        return;
    }
    // Unanswered for kLogQuietMs (the link down, its copy away or gone): one piece every kLogProbeMs until it answers, not a
    // window every kLogResendMs.
    const bool          quiet = now - to.heard_ms >= kLogQuietMs;
    const std::uint64_t window = quiet ? kLogPieceBytes : kLogWindowBytes;
    if (to.next == to.held) {
        to.moved_ms = now; // nothing in flight: no answer is late
    } else if (now - to.moved_ms >= (quiet ? kLogProbeMs : kLogResendMs)) {
        to.next = to.held; // lost on the way, or its copy is away: from the oldest again
        to.moved_ms = now;
    }
    while (to.next < whole_ && to.next - to.held < window) {
        const auto size = static_cast<std::size_t>(std::min<std::uint64_t>(kLogPieceBytes, whole_ - to.next));
        if (to.tokens < static_cast<long long>(size)) {
            break;
        }
        unsigned char buffer[wire::kMaxPayload];
        wire::Writer  w(buffer);
        // (its base what this link's copy said it holds, not base_: a copy that restarted holds none of the run and goes on from
        // there, whatever another link's copy still lacks)
        WriteLogPiece(w, LogPiece{run_, to.held, to.next, kept_.substr(static_cast<std::size_t>(to.next - base_), size)});
        const std::optional<wire::Datagram> datagram =
            w.ok() ? wire::Datagram::Build(wire::Kind::kLogPiece, own_, wire::PlayerSet(), w.data(), w.size()) : std::nullopt;
        if (!datagram || endpoint_->SendToLink(link, *datagram) != transport::Sent::kSent) {
            break;
        }
        to.tokens -= static_cast<long long>(size);
        to.next += size;
    }
}

// ---- the Endpoint's reader thread's ----

void CopyLogs::Heard(const transport::Received &received) {
    const wire::Header &h = received.datagram.header();
    if (!received.link) {
        return;
    }
    switch (h.kind) {
        case wire::Kind::kLogPiece: {
            wire::Reader                  r = received.datagram.payload("a log piece");
            const std::optional<LogPiece> piece = ReadLogPiece(r);
            if (piece && h.from) {
                TakePiece(*h.from, *received.link, *piece);
            }
            break;
        }
        case wire::Kind::kLogAck: {
            wire::Reader r = received.datagram.payload("a log ack");
            if (const std::optional<LogAck> ack = ReadLogAck(r)) {
                TakeAck(*received.link, *ack);
            }
            break;
        }
        case wire::Kind::kOfferAsk:
        case wire::Kind::kOfferPiece:
            if (CatchUpMoves(received.datagram)) {
                std::lock_guard<std::mutex> hold(lock_);
                out_[received.link->index()].catch_ms = Now();
            }
            break;
        default: break;
    }
}

// A piece's bytes into its player's section, its whole lines to the writer.
bool CopyLogs::TakeLines(PlayerNo from, const LogPiece &piece, bool bounded) {
    Incoming  &in = in_[from.row()];
    const bool first = piece.run != in.run;
    char       text[128];
    if (first) { // a new run of that player's game, or the first heard: its own section, from its byte 0
        const int runs = in.runs + 1;
        in = Incoming{};
        in.run = piece.run;
        in.runs = runs;
        std::snprintf(text, sizeof text, "==== player %d's log (run %08x), first heard %s ====\n", from.number(),
                      static_cast<unsigned>(piece.run), Clock().c_str());
        pending_ += text;
        last_ = from;
    }
    if (in.held < piece.base) {
        std::snprintf(text, sizeof text, "%s[partner log: %llu bytes the other copy did not keep]\n", in.line.empty() ? "" : "\n",
                      static_cast<unsigned long long>(piece.base - in.held));
        in.line += text;
        in.held = piece.base;
    }
    if (piece.offset <= in.held && piece.offset + piece.bytes.size() > in.held) {
        in.line.append(piece.bytes, static_cast<std::size_t>(in.held - piece.offset), std::string::npos);
        in.held = piece.offset + piece.bytes.size();
    }
    if (bounded && in.line.size() >= kLogLineMost && in.line.find('\n') == std::string::npos) {
        std::snprintf(text, sizeof text, "\n[partner log: a line over %zu bytes, cut here]\n", kLogLineMost);
        in.line += text;
        if (!std::exchange(line_said_, true)) {
            LogLine("partnerlog: player %d's log has a line over %zu bytes: written cut", from.number(), kLogLineMost);
        }
    }
    if (const std::size_t end = in.line.rfind('\n'); end != std::string::npos) { // its whole lines
        if (last_ != from) {
            std::snprintf(text, sizeof text, "---- player %d's log, on ----\n", from.number());
            pending_ += text;
            last_ = from;
        }
        pending_.append(in.line, 0, end + 1);
        in.line.erase(0, end + 1);
    }
    return first;
}

void CopyLogs::TakePiece(PlayerNo from, PeerIx link, const LogPiece &piece) {
    LogAck     answer{piece.run, 0};
    bool       first = false, lines = false;
    const bool bounded = !SwitchOn(TestSwitch::kCopyLogUnbounded);
    {
        std::lock_guard<std::mutex> hold(lock_);
        const Incoming             &in = in_[from.row()];
        if (bounded && piece.run != in.run && in.runs >= kLogRunsMost) { // (not answered: its copy asks on by a piece a probe)
            if (!std::exchange(runs_said_, true)) {
                LogLine("partnerlog: player %d's game began %d logs: no further one is kept", from.number(), kLogRunsMost);
            }
            return;
        }
        if (bounded && pending_.size() >= settings_.pending_most) { // (answered by what is held: the piece comes again)
            if (!std::exchange(pending_said_, true)) {
                LogLine("partnerlog: %zu bytes wait for partner-log.txt's disk: no more taken till they are written", pending_.size());
            }
        } else {
            first = TakeLines(from, piece, bounded);
        }
        answer.held = piece.run == in.run ? in.held : 0;
        lines = !pending_.empty();
    }
    if (lines) {
        wake_.notify_one();
    }
    if (first) {
        LogLine("partnerlog: player %d's log (run %08x) to %s", from.number(), static_cast<unsigned>(piece.run),
                Said(settings_.folder / "partner-log.txt").c_str());
    }
    unsigned char buffer[64];
    wire::Writer  w(buffer);
    WriteLogAck(w, answer);
    if (const std::optional<wire::Datagram> datagram = wire::Datagram::Build(wire::Kind::kLogAck, own_, wire::PlayerSet(), w.data(), w.size())) {
        endpoint_->SendToLink(link, *datagram);
    }
}

void CopyLogs::TakeAck(PeerIx link, const LogAck &ack) {
    if (ack.run != run_) {
        return;
    }
    const long long             now = Now();
    std::lock_guard<std::mutex> hold(lock_);
    Outgoing                   &to = out_[link.index()];
    to.heard_ms = now;
    if (ack.held > to.held && ack.held <= base_ + kept_.size()) {
        to.held = ack.held;
        to.next = std::max(to.next, to.held);
        to.moved_ms = now;
    }
}

// ---- this object's thread's: every file call ----

void CopyLogs::Run() {
    for (bool stop = false; !stop;) {
        {
            std::unique_lock<std::mutex> hold(lock_);
            const auto due = [this] { return stop_ || (!pending_.empty() && !SwitchOn(TestSwitch::kLogFilesInline)); };
            if (linked_) {
                wake_.wait_for(hold, std::chrono::milliseconds(kLogReadEveryMs), due);
            } else {
                wake_.wait(hold, [&] { return linked_ || due(); }); // (between links: nothing to read for)
            }
            stop = stop_;
        }
        if (stop || !SwitchOn(TestSwitch::kLogFilesInline)) { // (the twin: Frame does it, on the game's thread)
            Work();
        }
    }
}

void CopyLogs::Work() {
    std::lock_guard<std::mutex> files(files_lock_);
    if (const long long now = Now(); read_ms_ < 0 || now - read_ms_ >= kLogReadEveryMs) {
        read_ms_ = now;
        ReadOwn();
    }
    std::string text;
    {
        std::lock_guard<std::mutex> hold(lock_);
        text.swap(pending_);
    }
    if (!text.empty()) {
        WriteOut(text);
    }
}

// This copy's log from where the last read stopped. The game's logger writes its file out each 200 ms or sooner (Quill's
// sink_min_flush_interval), so nothing is asked of it here: LogSettle waits for as long as anything holds that logger (a
// console in its select mode: for good), and this thread is joined as the process ends.
void CopyLogs::ReadOwn() {
    if (settings_.log.empty()) {
        return;
    }
    if (!own_log_.is_open()) {
        own_log_.open(settings_.log, std::ios::binary);
        if (!own_log_.is_open()) {
            if (!unread_said_) {
                unread_said_ = true;
                LogLine("partnerlog: cannot read this copy's log %s", Said(settings_.log).c_str());
            }
            own_log_.clear();
            return;
        }
        own_log_.seekg(0, std::ios::end);
        const auto size = static_cast<std::uint64_t>(std::max<std::streamoff>(0, own_log_.tellg()));
        if (size > kLogKeepBytes) { // (a game that linked late: the newest, as what is kept is)
            read_at_ = size - kLogKeepBytes;
            std::lock_guard<std::mutex> hold(lock_);
            base_ = whole_ = read_at_;
        }
    }
    own_log_.clear(); // (the last read ended at the file's end)
    own_log_.seekg(static_cast<std::streamoff>(read_at_));
    std::string more;
    char        chunk[16384];
    while (own_log_.read(chunk, sizeof chunk), own_log_.gcount() > 0) {
        more.append(chunk, static_cast<std::size_t>(own_log_.gcount()));
    }
    if (more.empty()) {
        return;
    }
    std::lock_guard<std::mutex> hold(lock_);
    if (const std::size_t end = more.rfind('\n'); end != std::string::npos) {
        whole_ = read_at_ + end + 1;
    }
    read_at_ += more.size();
    kept_ += more;
    if (kept_.size() > kLogKeepBytes) { // the oldest go: the copy that lacks them says how many
        const std::size_t drop = kept_.size() - kLogKeepBytes;
        kept_.erase(0, drop);
        base_ += drop;
        whole_ = std::max(whole_, base_);
    }
}

void CopyLogs::WriteOut(const std::string &text) {
    if (!made_) { // the first lines this run takes: the earlier games' files move up one (partner-log.1.txt the last one's)
        made_ = true;
        const long long began = Now();
        if (settings_.making) {
            settings_.making();
        }
        const auto older = [this](int n) { return settings_.folder / ("partner-log." + std::to_string(n) + ".txt"); };
        const std::filesystem::path newest = settings_.folder / "partner-log.txt";
        std::error_code             error;
        std::filesystem::remove(older(kLogKeepFiles), error);
        for (int n = kLogKeepFiles - 1; n >= 1; --n) {
            std::filesystem::rename(older(n), older(n + 1), error);
        }
        std::filesystem::rename(newest, older(1), error);
        file_.open(newest, std::ios::binary | std::ios::trunc);
        if (!file_.is_open()) {
            LogLine("partnerlog: cannot make %s: the other copies' logs are not kept", Said(newest).c_str());
        }
        if (const long long took = Now() - began; took >= kLogSlowMakeMs) { // (a disk or a scanner holding it)
            LogLine("partnerlog: %s took %lld ms to make", Said(newest).c_str(), took);
        }
    }
    if (file_.is_open() && !full_) {
        const bool        bounded = !SwitchOn(TestSwitch::kCopyLogUnbounded);
        const std::size_t size = bounded ? static_cast<std::size_t>(std::min<std::uint64_t>(text.size(), settings_.file_most - written_)) : text.size();
        file_.write(text.data(), static_cast<std::streamsize>(size));
        written_ += size;
        if (size < text.size()) { // (what comes after is answered and let go, so no copy sends it again)
            full_ = true;
            file_ << "\n[partner log: full at " << settings_.file_most << " bytes: the rest is not kept]\n";
            LogLine("partnerlog: partner-log.txt is full at %llu bytes: the rest of the other copies' logs is not kept",
                    static_cast<unsigned long long>(settings_.file_most));
        }
        file_.flush(); // (at once: a crash of this copy keeps what came)
    }
}

} // namespace coop::session
