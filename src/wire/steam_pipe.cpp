// steam_pipe.cpp: the frames of a copy and its Steam helper, built and read (steam_pipe.hpp). Jep, 2026-12-09.
#include "coop/wire/steam_pipe.hpp"

#include "coop/wire/datagram.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::wire::pipe {
namespace {

// The frame's bytes put by one Writer: header, then the body, its length set once the body is whole.
class Builder {
public:
    Builder(PipeKind kind, std::size_t body_room) : bytes_(kFrameHeader + body_room), w_(bytes_.data(), bytes_.size()) {
        w_.put(static_cast<std::uint8_t>(kind));
        w_.put(std::uint32_t{0});
    }
    Writer &w() {
        return w_;
    }
    bool fits = true; // a value this kind does not take
    void Text(const std::string &text) {
        fits = fits && text.size() <= kMaxText;
        w_.put(static_cast<std::uint16_t>(text.size()));
        w_.bytes(text.data(), text.size());
    }
    std::optional<std::vector<unsigned char>> Done() {
        const std::size_t size = w_.size();
        if (!fits || !w_.ok() || size - kFrameHeader > kMaxBody) {
            return std::nullopt;
        }
        bytes_.resize(size);
        Writer(bytes_.data() + 1, 4).put(static_cast<std::uint32_t>(size - kFrameHeader));
        return std::move(bytes_);
    }

private:
    std::vector<unsigned char> bytes_;
    Writer                     w_;
};

std::size_t TextRoom(const std::string &text) {
    return 2 + text.size();
}

std::string TakeText(Reader &r, const char *name) {
    const auto           size = r.within(r.take<std::uint16_t>(name), 0, static_cast<std::int64_t>(kMaxText), name);
    const unsigned char *from = r.bytes(size, name);
    return from != nullptr ? std::string(from, from + size) : std::string();
}

std::vector<unsigned char> TakeRest(Reader &r, std::size_t low, std::size_t high, const char *name) {
    const std::size_t    n = r.left();
    r.fits(n >= low && n <= high, name, static_cast<long long>(n));
    const unsigned char *from = r.bytes(n, name);
    return from != nullptr ? std::vector<unsigned char>(from, from + n) : std::vector<unsigned char>();
}

bool Flag(Reader &r, const char *name) {
    return r.within(r.take<std::uint8_t>(name), 0, 1, name) != 0;
}

Reader Body(const Frame &f, PipeKind kind, const char *what) {
    Reader r(what, f.body.data(), f.body.size());
    r.fits(f.kind == kind, "kind", static_cast<long long>(f.kind));
    return r;
}

template <typename T> std::optional<T> Whole(Reader &r, T &&m) {
    if (!r.done("trailing bytes")) {
        return std::nullopt;
    }
    return std::optional<T>(std::move(m));
}

} // namespace

void PipeStream::Add(const void *data, std::size_t size) {
    if (broken_ || size == 0) {
        return;
    }
    if (at_ > 0 && at_ == bytes_.size()) {
        bytes_.clear();
        at_ = 0;
    }
    const auto *from = static_cast<const unsigned char *>(data);
    bytes_.insert(bytes_.end(), from, from + size);
}

std::optional<Frame> PipeStream::Next() {
    if (broken_ || bytes_.size() - at_ < kFrameHeader) {
        return std::nullopt;
    }
    Reader     r("a pipe frame", bytes_.data() + at_, bytes_.size() - at_);
    const auto kind = r.within(r.take<std::uint8_t>("kind"), 1, static_cast<int>(PipeKind::kCount) - 1, "kind");
    const auto length = r.within(r.take<std::uint32_t>("length"), 0, static_cast<std::int64_t>(kMaxBody), "length");
    if (!r.ok()) {
        broken_ = true;
        return std::nullopt;
    }
    if (r.left() < length) {
        return std::nullopt; // (the rest of its body is still on its way)
    }
    const unsigned char *body = r.bytes(length, "body");
    Frame                f{static_cast<PipeKind>(kind), std::vector<unsigned char>(body, body + length)};
    at_ += kFrameHeader + length;
    if (at_ > (1u << 20) && at_ * 2 > bytes_.size()) {
        bytes_.erase(bytes_.begin(), bytes_.begin() + static_cast<std::ptrdiff_t>(at_));
        at_ = 0;
    }
    return f;
}

std::string CutText(const std::string &text) {
    return text.size() <= kMaxText ? text : text.substr(0, kMaxText);
}

std::optional<std::vector<unsigned char>> BuildSend(const Send &m) {
    Builder b(PipeKind::kSend, 8 + m.bytes.size());
    b.fits = !m.bytes.empty() && m.bytes.size() <= kMaxDatagram;
    b.w().put(m.to);
    b.w().bytes(m.bytes.data(), m.bytes.size());
    return b.Done();
}

std::optional<std::vector<unsigned char>> BuildToggle(PipeKind kind, const Toggle &m) {
    Builder b(kind, 1 + TextRoom(m.tag));
    b.fits = kind == PipeKind::kListen || kind == PipeKind::kListFriends;
    b.w().put(static_cast<std::uint8_t>(m.on ? 1 : 0));
    b.Text(m.tag);
    return b.Done();
}

std::optional<std::vector<unsigned char>> BuildPick(const Pick &m) {
    Builder b(PipeKind::kPick, 8 + TextRoom(m.tag));
    b.w().put(m.lobby);
    b.Text(m.tag);
    return b.Done();
}

std::optional<std::vector<unsigned char>> BuildLobbySet(const LobbySet &m) {
    Builder b(PipeKind::kLobbySet, TextRoom(m.key) + TextRoom(m.value));
    b.fits = !m.key.empty();
    b.Text(m.key);
    b.Text(m.value);
    return b.Done();
}

std::optional<std::vector<unsigned char>> BuildId(PipeKind kind, std::uint64_t id) {
    Builder b(kind, 8);
    b.fits = kind == PipeKind::kCloseSession && id != 0;
    b.w().put(id);
    return b.Done();
}

std::optional<std::vector<unsigned char>> BuildText(PipeKind kind, const std::string &text) {
    Builder b(kind, TextRoom(text));
    b.fits = kind == PipeKind::kQuit || kind == PipeKind::kLog;
    b.Text(text);
    return b.Done();
}

std::optional<std::vector<unsigned char>> BuildArrived(const Arrived &m) {
    Builder b(PipeKind::kArrived, 8 + m.bytes.size());
    b.fits = !m.bytes.empty() && m.bytes.size() <= kMaxBody - 8;
    b.w().put(m.from);
    b.w().bytes(m.bytes.data(), m.bytes.size());
    return b.Done();
}

std::optional<std::vector<unsigned char>> BuildState(const State &m) {
    Builder b(PipeKind::kState, 1 + 8 + TextRoom(m.status) + 1 + 8 + 1 + 8 + 8 + TextRoom(m.join_name) + TextRoom(m.join_code) +
                                    TextRoom(m.refused));
    b.fits = m.listen <= 2 && m.join <= 3;
    b.w().put(static_cast<std::uint8_t>(m.up ? 1 : 0));
    b.w().put(m.self);
    b.Text(m.status);
    b.w().put(m.listen);
    b.w().put(m.lobby);
    b.w().put(m.join);
    b.w().put(m.join_lobby);
    b.w().put(m.join_host);
    b.Text(m.join_name);
    b.Text(m.join_code);
    b.Text(m.refused);
    return b.Done();
}

std::optional<std::vector<unsigned char>> BuildFriends(const Friends &m) {
    std::size_t room = 1 + 2;
    for (const FriendHost &h : m.hosts) {
        room += 8 + 8 + 1 + TextRoom(h.name) + TextRoom(h.seats);
    }
    Builder b(PipeKind::kFriends, room);
    b.fits = m.stands >= -1 && m.stands <= 1 && m.hosts.size() <= kMaxFriends;
    b.w().put(m.stands);
    b.w().put(static_cast<std::uint16_t>(m.hosts.size()));
    for (const FriendHost &h : m.hosts) {
        b.fits = b.fits && (h.flags & ~kFriendFlags) == 0;
        b.w().put(h.lobby);
        b.w().put(h.host);
        b.w().put(h.flags);
        b.Text(h.name);
        b.Text(h.seats);
    }
    return b.Done();
}

std::optional<std::vector<unsigned char>> BuildSession(const Session &m) {
    Builder b(PipeKind::kSession, 8 + 1 + TextRoom(m.line));
    b.fits = m.id != 0 && m.state >= -1 && m.state <= 5;
    b.w().put(m.id);
    b.w().put(m.state);
    b.Text(m.line);
    return b.Done();
}

std::optional<Send> ReadSend(const Frame &f) {
    Reader r = Body(f, PipeKind::kSend, "a pipe send");
    Send   m;
    m.to = r.take<std::uint64_t>("to");
    r.fits(m.to != 0, "to", 0);
    m.bytes = TakeRest(r, 1, kMaxDatagram, "bytes");
    return Whole(r, std::move(m));
}

std::optional<Toggle> ReadToggle(const Frame &f) {
    Reader r("a pipe toggle", f.body.data(), f.body.size());
    r.fits(f.kind == PipeKind::kListen || f.kind == PipeKind::kListFriends, "kind", static_cast<long long>(f.kind));
    Toggle m;
    m.on = Flag(r, "on");
    m.tag = TakeText(r, "tag");
    return Whole(r, std::move(m));
}

std::optional<Pick> ReadPick(const Frame &f) {
    Reader r = Body(f, PipeKind::kPick, "a pipe pick");
    Pick   m;
    m.lobby = r.take<std::uint64_t>("lobby");
    m.tag = TakeText(r, "tag");
    return Whole(r, std::move(m));
}

std::optional<LobbySet> ReadLobbySet(const Frame &f) {
    Reader   r = Body(f, PipeKind::kLobbySet, "a pipe lobby key");
    LobbySet m;
    m.key = TakeText(r, "key");
    r.fits(!m.key.empty(), "key", 0);
    m.value = TakeText(r, "value");
    return Whole(r, std::move(m));
}

std::optional<std::uint64_t> ReadId(const Frame &f) {
    Reader        r = Body(f, PipeKind::kCloseSession, "a pipe session close");
    std::uint64_t id = r.take<std::uint64_t>("id");
    r.fits(id != 0, "id", 0);
    return Whole(r, std::move(id));
}

std::optional<std::string> ReadText(const Frame &f) {
    Reader r("a pipe text", f.body.data(), f.body.size());
    r.fits(f.kind == PipeKind::kQuit || f.kind == PipeKind::kLog, "kind", static_cast<long long>(f.kind));
    std::string text = TakeText(r, "text");
    return Whole(r, std::move(text));
}

std::optional<Arrived> ReadArrived(const Frame &f) {
    Reader  r = Body(f, PipeKind::kArrived, "a pipe arrival");
    Arrived m;
    m.from = r.take<std::uint64_t>("from");
    r.fits(m.from != 0, "from", 0);
    // (any size a Steam user sent: the copy's own checked parse refuses one that is no datagram of ours)
    m.bytes = TakeRest(r, 1, kMaxBody - 8, "bytes");
    return Whole(r, std::move(m));
}

std::optional<State> ReadState(const Frame &f) {
    Reader r = Body(f, PipeKind::kState, "a pipe state");
    State  m;
    m.up = Flag(r, "up");
    m.self = r.take<std::uint64_t>("self");
    m.status = TakeText(r, "status");
    m.listen = r.within(r.take<std::uint8_t>("listen"), 0, 2, "listen");
    m.lobby = r.take<std::uint64_t>("lobby");
    m.join = r.within(r.take<std::uint8_t>("join"), 0, 3, "join");
    m.join_lobby = r.take<std::uint64_t>("join_lobby");
    m.join_host = r.take<std::uint64_t>("join_host");
    m.join_name = TakeText(r, "join_name");
    m.join_code = TakeText(r, "join_code");
    m.refused = TakeText(r, "refused");
    return Whole(r, std::move(m));
}

std::optional<Friends> ReadFriends(const Frame &f) {
    Reader  r = Body(f, PipeKind::kFriends, "a pipe friends list");
    Friends m;
    m.stands = r.within(r.take<std::int8_t>("stands"), -1, 1, "stands");
    const auto count = r.within(r.take<std::uint16_t>("count"), 0, static_cast<std::int64_t>(kMaxFriends), "count");
    for (std::uint16_t i = 0; i < count && r.ok(); ++i) {
        FriendHost h;
        h.lobby = r.take<std::uint64_t>("lobby");
        h.host = r.take<std::uint64_t>("host");
        h.flags = r.take<std::uint8_t>("flags");
        r.fits((h.flags & ~kFriendFlags) == 0, "flags", h.flags);
        h.name = TakeText(r, "name");
        h.seats = TakeText(r, "seats");
        m.hosts.push_back(std::move(h));
    }
    return Whole(r, std::move(m));
}

std::optional<Session> ReadSession(const Frame &f) {
    Reader  r = Body(f, PipeKind::kSession, "a pipe session");
    Session m;
    m.id = r.take<std::uint64_t>("id");
    r.fits(m.id != 0, "id", 0);
    m.state = r.within(r.take<std::int8_t>("state"), -1, 5, "state");
    m.line = TakeText(r, "line");
    return Whole(r, std::move(m));
}

} // namespace coop::wire::pipe
