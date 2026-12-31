// socket.cpp: a copy's UDP link end (socket.hpp; design-principles C1, C2, G2). Jep, 2026-12-08.
// The system's socket calls are declared here by hand, as DC1's netplay_socket.cpp did: the port's own headers and the
// system's socket headers do not go together, and this file needs thirteen functions. Windows only for now (ChronicleTwo's
// one target of ours); another system's calls go in this file, behind the same private functions.
#include "coop/transport/socket.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "coop/core/crashed.hpp"
#include "coop/wire/writer.hpp"
#include "coop/core/log_line.hpp"

#if !defined(_WIN32)
#error "transport/socket.cpp: the socket calls of this system are not written yet (Windows only)"
#endif

extern "C" {
__declspec(dllimport) int __stdcall            WSAStartup(unsigned short version, void *data);
__declspec(dllimport) int __stdcall            WSACleanup();
__declspec(dllimport) int __stdcall            WSAGetLastError();
__declspec(dllimport) std::uintptr_t __stdcall socket(int family, int type, int protocol);
__declspec(dllimport) int __stdcall            bind(std::uintptr_t socket, const void *address, int size);
__declspec(dllimport) int __stdcall            sendto(std::uintptr_t socket, const void *data, int size, int flags, const void *to, int to_size);
__declspec(dllimport) int __stdcall            recvfrom(std::uintptr_t socket, void *data, int size, int flags, void *from, int *from_size);
__declspec(dllimport) int __stdcall            ioctlsocket(std::uintptr_t socket, long command, unsigned long *argument);
__declspec(dllimport) int __stdcall            connect(std::uintptr_t socket, const void *address, int size);
__declspec(dllimport) int __stdcall            getsockname(std::uintptr_t socket, void *address, int *size);
__declspec(dllimport) int __stdcall            closesocket(std::uintptr_t socket);
__declspec(dllimport) int __stdcall            setsockopt(std::uintptr_t socket, int level, int name, const void *value, int size);
__declspec(dllimport) int __stdcall            getsockopt(std::uintptr_t socket, int level, int name, void *value, int *size);
__declspec(dllimport) int __stdcall            SetHandleInformation(std::uintptr_t object, unsigned long mask, unsigned long flags); // (kernel32)
struct CoopPollFd { // (WSAPOLLFD's layout)
    std::uintptr_t fd;
    short          events;
    short          revents;
};
__declspec(dllimport) int __stdcall WSAPoll(CoopPollFd *fds, unsigned long count, int timeout_ms);
struct CoopSockAddr { // (sockaddr_in's layout)
    std::uint16_t family = 2; // AF_INET
    std::uint16_t port = 0;    // network order
    std::uint32_t address = 0; // network order
    std::uint8_t  zero[8] = {};
};
struct CoopAddrInfo { // (addrinfo's layout)
    int           flags, family, socktype, protocol;
    std::size_t   length;
    char         *name;
    CoopSockAddr *address;
    CoopAddrInfo *next;
};
__declspec(dllimport) int __stdcall  getaddrinfo(const char *node, const char *service, const CoopAddrInfo *hints, CoopAddrInfo **out);
__declspec(dllimport) void __stdcall freeaddrinfo(CoopAddrInfo *info);
}

namespace coop::transport {
namespace {

constexpr int            kInet = 2, kDatagramType = 2, kUdp = 17;
constexpr std::uintptr_t kNoSocket = ~std::uintptr_t{0};
constexpr int            kConnReset = 10054; // WSAECONNRESET
constexpr int            kBuffer = 4 << 20;  // room for a burst between two reads (DC1: the default 64 KB lost most of one)

using SockAddr = CoopSockAddr;
static_assert(sizeof(SockAddr) == 16);
static_assert(sizeof(CoopAddrInfo) == 48);

constexpr unsigned char kPunch[4] = {'D', 'C', 'N', 'P'}; // a punch's bytes (DC1's)
constexpr int           kStunPort = 3478;                 // a server named with no port
constexpr int           kStunAsks = 3;
constexpr long long     kStunEveryMs = 700, kStunLastMs = 1500;

constexpr std::uint16_t Swap16(std::uint16_t v) {
    return static_cast<std::uint16_t>((v << 8) | (v >> 8));
}
constexpr std::uint32_t Swap32(std::uint32_t v) {
    return (v << 24) | ((v << 8) & 0x00FF0000u) | ((v >> 8) & 0x0000FF00u) | (v >> 24);
}
SockAddr ToSystem(const Address &a) {
    SockAddr s;
    s.port = Swap16(a.port);
    s.address = Swap32(a.ip);
    return s;
}
Address FromSystem(const SockAddr &s) {
    return Address{Swap32(s.address), Swap16(s.port)};
}

} // namespace

std::optional<Address> Address::Parse(const char *text, int port) {
    unsigned part[4] = {};
    int      used = 0;
    if (text == nullptr || std::sscanf(text, "%3u.%3u.%3u.%3u%n", &part[0], &part[1], &part[2], &part[3], &used) != 4) {
        return std::nullopt;
    }
    if (text[used] == ':') {
        int named = 0, more = 0;
        if (std::sscanf(text + used + 1, "%5d%n", &named, &more) != 1 || text[used + 1 + more] != '\0') {
            return std::nullopt;
        }
        port = named;
    } else if (text[used] != '\0') {
        return std::nullopt;
    }
    std::uint32_t ip = 0;
    for (unsigned number : part) {
        if (number > 255) {
            return std::nullopt;
        }
        ip = (ip << 8) | number;
    }
    if (ip == 0 || port < 1 || port > 65535) {
        return std::nullopt;
    }
    return Address{ip, static_cast<std::uint16_t>(port)};
}

std::string Address::Text() const {
    char text[32];
    std::snprintf(text, sizeof text, "%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255u, (ip >> 8) & 255u, ip & 255u, static_cast<unsigned>(port));
    return text;
}

bool Address::home() const {
    const std::uint32_t a = ip >> 24, b = (ip >> 16) & 255u;
    return a == 10 || a == 127 || a == 0 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b < 32) || (a == 169 && b == 254) ||
           (a == 100 && b >= 64 && b < 128);
}

std::string Address::LogText() const {
    return home() ? Text() : "internet:" + std::to_string(port);
}

bool MayAskOutside(const std::string &server) {
    const auto set = [](const char *name) {
        const char *value = std::getenv(name);
        return value != nullptr && *value != 0;
    };
    return !(set("DC2_ROW_LOG") || set("DC2_LOBBY_ROW") || set("DC2_LINK_ROW")) || server.rfind("127.", 0) == 0;
}

std::optional<Address> LocalAddress() {
    alignas(8) unsigned char wsa[1024];
    if (WSAStartup(0x0202, wsa) != 0) {
        return std::nullopt;
    }
    std::optional<Address> found;
    // A datagram socket "connected" to an outside address sends nothing; the system only picks the interface its route
    // leaves by, whose address getsockname then gives.
    if (const std::uintptr_t probe = socket(kInet, kDatagramType, kUdp); probe != kNoSocket) {
        const SockAddr outside = ToSystem(Address{0x08080808u, 53});
        SockAddr       local;
        int            size = sizeof local;
        if (connect(probe, &outside, sizeof outside) == 0 && getsockname(probe, &local, &size) == 0 && local.address != 0) {
            found = FromSystem(local);
        }
        closesocket(probe);
    }
    WSACleanup();
    return found;
}

long long Endpoint::NowMs() {
    return kRealClock.NowMs();
}

std::unique_ptr<Endpoint> Endpoint::Open(const Options &options, std::string *why) {
    const auto fail = [&](const char *what) {
        if (why != nullptr) {
            *why = what;
        }
        coop::LogLine("transport: %s (UDP ports %d to %d)\n", what, options.ports.first, options.ports.first + options.ports.count - 1);
        return std::unique_ptr<Endpoint>();
    };
    alignas(8) unsigned char wsa[1024];
    if (WSAStartup(0x0202, wsa) != 0) {
        return fail("the system's sockets did not start");
    }
    const std::uintptr_t s = socket(kInet, kDatagramType, kUdp);
    if (s == kNoSocket) {
        WSACleanup();
        return fail("no socket");
    }
    // The port is this process's alone: a socket is inheritable by default, and a helper this copy starts would hold the
    // port open after the game had gone (DC1: the next copy "cannot listen").
    SetHandleInformation(s, 1, 0); // HANDLE_FLAG_INHERIT off
    // And no other socket binds it beside this one (s7-pt1-crash, Playtest 1): Windows lets a bind to 127.0.0.1:P sit beside
    // another's bind to every address on P, and gives the first the datagrams sent to 127.0.0.1:P. A player hosts on every
    // address; a second copy on that PC joining 127.0.0.1 then took the host's own port and asked itself. Claimed alone, a
    // taken port refuses every bind on it, whichever address, and the copy takes the next of its range.
    const int on = 1;
    setsockopt(s, 0xFFFF, ~4, &on, sizeof on); // SOL_SOCKET, SO_EXCLUSIVEADDRUSE (~SO_REUSEADDR)
    int bound = 0;
    for (int i = 0; i < options.ports.count && bound == 0; ++i) {
        const int port = options.ports.first + i;
        if (port < 1 || port > 65535) {
            break;
        }
        const SockAddr local = ToSystem(Address{options.loopback_only ? 0x7F000001u : 0u, static_cast<std::uint16_t>(port)});
        if (bind(s, &local, sizeof local) == 0) {
            bound = port;
        }
    }
    if (bound == 0) {
        closesocket(s);
        WSACleanup();
        return fail("cannot listen: every port of this copy's range is taken");
    }
    setsockopt(s, 0xFFFF, 0x1002, &kBuffer, sizeof kBuffer); // SOL_SOCKET, SO_RCVBUF
    setsockopt(s, 0xFFFF, 0x1001, &kBuffer, sizeof kBuffer); // SO_SNDBUF
    unsigned long nonblocking = 1;
    ioctlsocket(s, static_cast<long>(0x8004667E), &nonblocking); // FIONBIO

    std::unique_ptr<Endpoint> e(new Endpoint());
    e->socket_ = s;
    e->port_ = bound;
    e->here_ = UdpPlace{options.loopback_only ? 0x7F000001u : 0u, bound};
    e->shape_ = options.shape;
    e->session_ = options.session;
    e->clock_ = options.clock != nullptr ? options.clock : &kRealClock;
    e->random_.seed(options.shape.seed * 2u + static_cast<unsigned>(options.shape.copy >= 0 ? options.shape.copy : bound));
    coop::LogLine("transport: socket on UDP port %d%s\n", bound, options.loopback_only ? ", loopback only" : "");
    if (e->shape_.on()) {
        coop::LogLine("transport: test: link shaping on port %d: %d%% loss, %d ms delay, up to %d ms more\n", bound, e->shape_.loss_pct,
                      e->shape_.delay_ms, e->shape_.jitter_ms);
    }
    e->clock_->Listening(e->here_, true);
    e->clock_->Enter(); // (the reader counts on the clock from its start, not from when it first runs: it leaves as it ends)
    e->reader_ = std::thread(&Endpoint::Run, e.get());
    return e;
}

bool Endpoint::alone() const {
    int on = 0, size = sizeof on;
    return getsockopt(socket_, 0xFFFF, ~4, &on, &size) == 0 && on != 0; // SOL_SOCKET, SO_EXCLUSIVEADDRUSE
}

Endpoint::~Endpoint() {
    stop_ = true;
    if (reader_.joinable()) {
        clock_->Listening(here_, false);
        JoinOnClock(*clock_, reader_, reader_over_); // (no read of a socket being closed)
    }
    // What the shaping holds is on its way, as a link's datagrams in flight arrive after their sender is gone: each still goes
    // as it falls due (a test's shaped link only, its delay and more at most; s7-lockstep: a
    // copy's last word was lost here). Nothing new is held: no reader calls Handle now.
    while (true) {
        {
            std::lock_guard<std::mutex> hold(lock_);
            ReleaseLocked();
            if (held_.empty()) {
                break;
            }
        }
        clock_->SleepMs(1);
    }
    closesocket(socket_);
    WSACleanup();
}

void Endpoint::SetLink(PeerIx link, Address address) {
    std::lock_guard<std::mutex> hold(lock_);
    links_[link.index()] = Link{address, LinkStatus{}};
    links_[link.index()].status.set = true;
}

void Endpoint::ForgetLink(PeerIx link) {
    std::lock_guard<std::mutex> hold(lock_);
    const Address               gone = links_[link.index()].address;
    links_[link.index()] = Link{};
    for (std::optional<PeerIx> &route : routes_) {
        if (route == link) {
            route.reset();
        }
    }
    std::erase_if(held_, [&](const Held &h) { return h.to == gone; });
}

std::optional<Address> Endpoint::LinkAddress(PeerIx link) const {
    std::lock_guard<std::mutex> hold(lock_);
    const Link                 &row = links_[link.index()];
    return row.status.set ? std::optional<Address>(row.address) : std::nullopt;
}

std::optional<PeerIx> Endpoint::RouteOf(PlayerNo player) const {
    std::lock_guard<std::mutex> hold(lock_);
    return routes_[player.row()];
}

LinkStatus Endpoint::Status(PeerIx link) const {
    std::lock_guard<std::mutex> hold(lock_);
    return links_[link.index()].status;
}

// (lock_ held) A copy behind a relay: of its players the one heard last (a copy names one of them in most of what it says).
std::optional<LinkStatus> Endpoint::BehindLocked(wire::PlayerSet copy) const {
    std::optional<LinkStatus> newest;
    for (PlayerNo player : AllPlayers()) {
        const LinkStatus &one = behind_[player.row()];
        if (copy.Has(player) && one.set && routes_[player.row()] && (!newest || one.last_heard_ms > newest->last_heard_ms)) {
            newest = one;
        }
    }
    return newest;
}

std::optional<LinkStatus> Endpoint::StatusTo(wire::PlayerSet copy) const {
    {
        std::lock_guard<std::mutex> hold(lock_);
        if (const std::optional<LinkStatus> behind = BehindLocked(copy)) {
            return behind;
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<PeerIx> link = copy.Has(player) ? RouteOf(player) : std::nullopt) {
            return Status(*link);
        }
    }
    return std::nullopt;
}

Sent Endpoint::ProbeTo(wire::PlayerSet copy, std::uint32_t nonce) {
    for (PlayerNo player : AllPlayers()) {
        const std::optional<PeerIx> link = copy.Has(player) ? RouteOf(player) : std::nullopt;
        if (!link) {
            continue;
        }
        std::optional<wire::Datagram> through;
        {
            std::lock_guard<std::mutex> hold(lock_);
            if (const std::optional<PlayerNo> own = FirstOwnLocked(); own && BehindLocked(copy)) { // (named both ways: the relay passes it on, and its answer back)
                through = wire::BuildProbe(wire::Kind::kProbe, own, wire::Probe{nonce, 0}, wire::PlayerSet::Of(player));
            }
        }
        return through ? SendToLink(*link, *through) : Probe(*link, nonce);
    }
    return Sent::kNoLink;
}

// What a probe is answered with: its bytes, and how this copy's game goes.
wire::Probe Endpoint::AnswerLocked(const wire::Probe &probe) const {
    wire::Probe     answer = probe;
    answer.loads = loads_.load(); // (first: InLoad stamps before it changes this, so no load's length is ever said with "no load")
    const long long stepped = stepped_ms_.load();
    answer.stood_ms = stepped < 0 ? 0 : static_cast<std::uint32_t>(std::clamp<long long>(Now() - stepped, 0, std::numeric_limits<std::uint32_t>::max()));
    return answer;
}

void Endpoint::GoesOn() {
    stepped_ms_.store(Now());
}

long long Endpoint::StoodMs() const {
    const long long stepped = stepped_ms_.load();
    return stepped < 0 ? 0 : std::max(0LL, Now() - stepped);
}

void Endpoint::InLoad(bool loads) {
    GoesOn();
    loads_.store(loads);
}

std::optional<PlayerNo> Endpoint::FirstOwnLocked() const {
    for (PlayerNo player : AllPlayers()) {
        if (own_.Has(player)) {
            return player;
        }
    }
    return std::nullopt;
}

void Endpoint::SetOwn(wire::PlayerSet own) {
    std::lock_guard<std::mutex> hold(lock_);
    own_ = own;
}

void Endpoint::SetRoute(PlayerNo player, std::optional<PeerIx> link) {
    std::lock_guard<std::mutex> hold(lock_);
    if (routes_[player.row()] != link) {
        behind_[player.row()] = LinkStatus{}; // (heard anew by its new way)
    }
    routes_[player.row()] = link;
}

Counts Endpoint::counts() const {
    std::lock_guard<std::mutex> hold(lock_);
    return counts_;
}

// The one socket write of the layer (netlint.py: one sendto, here).
// A STUN request and a punch, which are no datagram of the wire's, go out beside it, by the same one write.
void Endpoint::SendNow(const Address &to, const wire::Datagram &datagram) {
    if (CutLocked()) { // (a test's pulled cable: Cut)
        ++counts_.cut_drop;
        if (cut_lost_) {
            cut_lost_(datagram);
        }
        return;
    }
    NoteSentLocked(to);
    Write(to, datagram.bytes(wire::SenderKey()), datagram.size());
}

void Endpoint::Write(const Address &to, const unsigned char *data, std::size_t size) {
    const SockAddr system = ToSystem(to);
    const bool here = (to.ip >> 24) == 0x7F; // (loopback, a mock router's 127.0.0.2 too)
    if (here) {
        clock_->Sent({to.ip, to.port}); // (an emulated clock waits for it to be read)
    }
    const int sent = sendto(socket_, data, static_cast<int>(size), 0, &system, sizeof system);
    if (sent < 0 && here) {
        clock_->Taken({to.ip, to.port}); // (the system refused it: nothing is on its way)
    }
}

bool Endpoint::CutLocked() const {
    return cut_until_ms_ >= 0 && Now() < cut_until_ms_;
}

void Endpoint::NoteSentLocked(const Address &to) {
    ++counts_.udp_sent;
    if (sent_to_.size() < kSentToMost && std::find(sent_to_.begin(), sent_to_.end(), to) == sent_to_.end()) {
        sent_to_.push_back(to);
    }
}

void Endpoint::StunStart(const std::string &server) {
    std::lock_guard<std::mutex> hold(lock_);
    if (stun_ != Stun::kNotAsked || server.empty() || server == "off") {
        return;
    }
    if (!MayAskOutside(server)) {
        coop::LogLine("transport: internet address: not asked (a test's copy)\n");
        return;
    }
    const std::size_t colon = server.rfind(':');
    const std::string host = server.substr(0, colon);
    stun_name_ = server;
    stun_at_ = Address{0, static_cast<std::uint16_t>(colon == std::string::npos ? kStunPort : std::atoi(server.c_str() + colon + 1))};
    std::random_device random;
    for (unsigned char &byte : stun_id_) {
        byte = static_cast<unsigned char>(random());
    }
    stun_ = Stun::kAsking;
    stun_asks_ = 0;
    stun_server_ = std::make_shared<StunServer>();
    if (const std::optional<Address> typed = Address::Parse(host.c_str(), 1)) { // (an address: nothing to look up)
        stun_server_->ip = typed->ip;
        stun_server_->done = true;
        return;
    }
    std::thread([host, found = stun_server_] {
        std::uint32_t ip = 0;
        if (alignas(8) unsigned char wsa[1024]; WSAStartup(0x0202, wsa) == 0) {
            CoopAddrInfo hints{};
            hints.family = kInet;
            hints.socktype = kDatagramType;
            CoopAddrInfo *list = nullptr;
            if (getaddrinfo(host.c_str(), nullptr, &hints, &list) == 0 && list != nullptr) {
                ip = FromSystem(*list->address).ip;
                freeaddrinfo(list);
            }
            WSACleanup();
        }
        found->ip = ip;
        found->done = true;
    }).detach();
}

// The STUN ask's next step as it falls due, on the reader thread.
void Endpoint::StunStep() {
    std::lock_guard<std::mutex> hold(lock_);
    if (stun_ != Stun::kAsking || !stun_server_->done.load() || CutLocked()) {
        return;
    }
    const long long now = Now();
    if (stun_asks_ == 0) {
        stun_at_.ip = stun_server_->ip.load();
        if (stun_at_.ip == 0) {
            stun_ = Stun::kNoAnswer;
            coop::LogLine("transport: internet address: cannot find %s\n", stun_name_.c_str());
            return;
        }
    } else if (now < stun_due_ms_) {
        return;
    }
    if (stun_asks_ == kStunAsks) {
        stun_ = Stun::kNoAnswer;
        coop::LogLine("transport: internet address: no STUN answer from %s\n", stun_name_.c_str());
        return;
    }
    const auto request = wire::StunRequest(stun_id_);
    Write(stun_at_, request.data(), request.size());
    ++stun_asks_;
    stun_due_ms_ = now + kStunEveryMs + (stun_asks_ == kStunAsks ? kStunLastMs : 0);
}

Stun Endpoint::stun() const {
    std::lock_guard<std::mutex> hold(lock_);
    return stun_;
}

std::optional<Address> Endpoint::Outside() const {
    std::lock_guard<std::mutex> hold(lock_);
    return stun_ == Stun::kAnswered ? std::optional<Address>(outside_) : std::nullopt;
}

bool Endpoint::StrictNat() const {
    std::lock_guard<std::mutex> hold(lock_);
    return stun_ == Stun::kAnswered && ((outside_.ip >> 22) == (0x64400000u >> 22) || outside_.port != port_);
}

void Endpoint::Punch(Address to) {
    std::lock_guard<std::mutex> hold(lock_);
    if (to.ip == 0 || CutLocked()) {
        return;
    }
    NoteSentLocked(to);
    Write(to, kPunch, sizeof kPunch);
}

void Endpoint::LanSearch(std::uint32_t broadcast, PortRange hosts) {
    std::lock_guard<std::mutex> hold(lock_);
    const int on = 1;
    if (setsockopt(socket_, 0xFFFF, 0x0020, &on, sizeof on) != 0) { // SOL_SOCKET, SO_BROADCAST
        coop::LogLine("transport: cannot broadcast on the home network\n");
        return;
    }
    lan_ = broadcast;
    lan_hosts_ = hosts;
}

void Endpoint::LanBroadcast(const wire::Datagram &datagram) {
    std::lock_guard<std::mutex> hold(lock_);
    if (lan_ == 0 || CutLocked()) {
        return;
    }
    for (int i = 0; i < lan_hosts_.count; ++i) { // (DC1: the host's one port. Here a host has the first free of its range)
        Write(Address{lan_, static_cast<std::uint16_t>(lan_hosts_.first + i)}, datagram.bytes(wire::SenderKey()), datagram.size());
    }
}

// What comes for the door, not for a link: the STUN server's answer to this socket's ask, and a friend's punch, which only opens
// the way. True: taken. Counted as DC1 counts them: a punch is heard, STUN's answer is not.
bool Endpoint::TakeOutside(const unsigned char *data, std::size_t size, const Address &from) {
    std::lock_guard<std::mutex> hold(lock_);
    if (CutLocked() && !cut_sends_only_) { // (a test's pulled cable: Handle counts it)
        return false;
    }
    if (stun_ != Stun::kNotAsked && from == stun_at_ && wire::StunAnswers(data, size, stun_id_)) {
        const std::optional<wire::StunMapped> mapped = wire::ReadStunAnswer(data, size, stun_id_);
        if (mapped && stun_ != Stun::kAnswered) {
            stun_ = Stun::kAnswered;
            outside_ = Address{mapped->ip, mapped->port};
            const bool carrier = (mapped->ip >> 22) == (0x64400000u >> 22);
            coop::LogLine("transport: this PC's internet address found, port %d (STUN; this PC listens on %d)%s\n", outside_.port, port_,
                          carrier || outside_.port != port_ ? ": likely carrier-grade or strict NAT, so joining by address may not work" : "");
        }
        return true;
    }
    ++counts_.udp_heard;
    counts_.last_from = from;
    if (std::find(sent_to_.begin(), sent_to_.end(), from) == sent_to_.end()) {
        ++counts_.udp_fresh;
        counts_.fresh_from = from;
    }
    return size == sizeof kPunch && std::equal(data, data + size, kPunch);
}

// What the shaping held and is now due (lock_ held).
void Endpoint::ReleaseLocked() {
    const long long now = Now();
    for (std::size_t i = 0; i < held_.size();) {
        if (held_[i].due_ms <= now) {
            SendNow(held_[i].to, held_[i].datagram);
            held_.erase(held_.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

// Every datagram this copy sends, its own and those it passes on, by one way (lock_ held): its own under its session, one it
// passes on under its first sender's.
void Endpoint::SendLocked(const Address &to, const wire::Datagram &original) {
    ++counts_.sent;
    const bool           stamp = session_ != 0 && !original.header().relayed;
    const wire::Datagram datagram = stamp ? original.Stamped(session_, wire::SenderKey()) : original;
    if (!shape_.on()) {
        SendNow(to, datagram);
        return;
    }
    ReleaseLocked();
    if (shape_.loss_mille > 0 ? std::uniform_int_distribution<int>(0, 999)(random_) < shape_.loss_mille
                              : std::uniform_int_distribution<int>(0, 99)(random_) < shape_.loss_pct) {
        ++counts_.shaped_drop;
        return;
    }
    const int more = shape_.jitter_ms > 0 ? std::uniform_int_distribution<int>(0, shape_.jitter_ms)(random_) : 0;
    long long left = Now();
    if (shape_.rate_kbit > 0) {
        uplink_free_ms_ = std::max(uplink_free_ms_, static_cast<double>(left)) + static_cast<double>(datagram.size()) * 8.0 / shape_.rate_kbit;
        left = static_cast<long long>(uplink_free_ms_);
    }
    held_.push_back(Held{left + shape_.delay_ms + more, to, datagram});
}

void Endpoint::Cut(long long ms, bool sends_only, std::function<void(const wire::Datagram &)> lost) {
    std::lock_guard<std::mutex> hold(lock_);
    cut_until_ms_ = Now() + std::max(0LL, ms);
    cut_sends_only_ = sends_only;
    cut_lost_ = std::move(lost);
    coop::LogLine("transport: test: the cable of port %d out for %lld ms: nothing sent%s\n", port_, ms, sends_only ? "" : " or read");
}

void Endpoint::Freeze(long long ms) {
    frozen_until_ms_.store(Now() + std::max(0LL, ms));
    coop::LogLine("transport: test: port %d frozen for %lld ms: nothing read, no probe answered\n", port_, ms);
}

void Endpoint::SetSession(std::uint32_t session) {
    std::lock_guard<std::mutex> hold(lock_); // (the one sender's stamp reads it under the lock: SendLocked)
    session_ = session;
}

void Endpoint::SetShape(const LinkShape &shape) {
    std::lock_guard<std::mutex> hold(lock_);
    if (shape.loss_pct == shape_.loss_pct && shape.delay_ms == shape_.delay_ms && shape.jitter_ms == shape_.jitter_ms && shape.seed == shape_.seed &&
        shape.rate_kbit == shape_.rate_kbit && shape.loss_mille == shape_.loss_mille) {
        return;
    }
    shape_ = shape;
    random_.seed(shape.seed * 2u + static_cast<unsigned>(shape.copy >= 0 ? shape.copy : port_));
    coop::LogLine("transport: test: link shaping on port %d from now: %d%% loss (%d in 1000), %d ms delay, up to %d ms more, %d kbit/s (0: any)\n", port_,
                  shape_.loss_pct, shape_.loss_mille, shape_.delay_ms, shape_.jitter_ms, shape_.rate_kbit);
}

Sent Endpoint::SendToLink(PeerIx link, const wire::Datagram &datagram) {
    std::lock_guard<std::mutex> hold(lock_);
    const Link                 &row = links_[link.index()];
    if (!row.status.set) {
        return Sent::kNoLink;
    }
    SendLocked(row.address, datagram);
    return Sent::kSent;
}

void Endpoint::SetHello(const unsigned char *hello, std::size_t size) {
    std::lock_guard<std::mutex> hold(lock_);
    hello_.assign(hello, hello + size);
    hello_comes_ = false;
}

void Endpoint::HelloComes() {
    std::lock_guard<std::mutex> hold(lock_);
    hello_comes_ = true;
}

void Endpoint::TakesFriends(bool takes) {
    takes_friends_.store(takes);
}

void Endpoint::SendToAddress(Address to, const wire::Datagram &datagram) {
    std::lock_guard<std::mutex> hold(lock_);
    SendLocked(to, datagram);
}

wire::PlayerSet Endpoint::SendToPlayers(wire::Kind kind, PlayerNo from, wire::PlayerSet to, const void *payload, std::size_t size) {
    std::lock_guard<std::mutex> hold(lock_);
    return SendToPlayersLocked(kind, from, to, payload, size);
}

wire::PlayerSet Endpoint::SendToPlayersLocked(wire::Kind kind, PlayerNo from, wire::PlayerSet to, const void *payload, std::size_t size) {
    if (!own_.Has(from) || size > wire::kMaxPayload) {
        return to;
    }
    wire::PlayerSet unsent = to.Without(own_);
    for (int i = 0; i < kMaxPlayers; ++i) {
        const std::optional<PeerIx> link = PeerIx::FromIndex(i);
        wire::PlayerSet             reached;
        for (PlayerNo player : AllPlayers()) {
            if (unsent.Has(player) && routes_[player.row()] == link) {
                reached = reached.With(wire::PlayerSet::Of(player));
            }
        }
        if (reached.empty() || !links_[i].status.set) {
            continue;
        }
        if (const std::optional<wire::Datagram> datagram = wire::Datagram::Build(kind, from, reached, payload, size)) {
            SendLocked(links_[i].address, *datagram);
            unsent = unsent.Without(reached);
            for (PlayerNo player : AllPlayers()) {
                // (a load's rest words are its reader thread's: past their last frame they say nothing new, and the beat alone says it loads)
                if (reached.Has(player) && kind != wire::Kind::kBeat && kind != wire::Kind::kRest && !wire::LogKind(kind)) {
                    said_ms_[player.row()] = Now();
                }
            }
        }
    }
    return unsent;
}

void Endpoint::BeatTo(wire::PlayerSet hearers, std::weak_ptr<const void> while_here) {
    std::lock_guard<std::mutex> hold(lock_);
    beat_to_ = hearers;
    beat_while_ = std::move(while_here);
}

// The reader thread's, each time round (every 5 ms at most; a frozen copy's never).
void Endpoint::Beat() {
    std::lock_guard<std::mutex> hold(lock_);
    const long long               now = Now();
    const std::optional<PlayerNo> own = FirstOwnLocked();
    if (beat_to_.empty() || !own || now - beat_ms_ < kBeatEveryMs || beat_while_.expired()) {
        return;
    }
    wire::PlayerSet due;
    for (PlayerNo player : AllPlayers()) {
        due = beat_to_.Has(player) && now - said_ms_[player.row()] >= kBeatAfterMs ? due.With(wire::PlayerSet::Of(player)) : due;
    }
    if (due.empty()) {
        return;
    }
    beat_ms_ = now;
    unsigned char buffer[wire::kProbeHead];
    wire::Writer  w(buffer);
    wire::WriteProbe(w, AnswerLocked(wire::Probe{}));
    (void)SendToPlayersLocked(wire::Kind::kBeat, *own, due, w.data(), w.size());
}

Sent Endpoint::Probe(PeerIx link, std::uint32_t nonce) {
    const std::optional<wire::Datagram> probe = wire::BuildProbe(wire::Kind::kProbe, std::nullopt, wire::Probe{nonce, 0});
    return probe ? SendToLink(link, *probe) : Sent::kNoLink;
}

std::optional<PeerIx> Endpoint::LinkOfLocked(const Address &from) const {
    for (int i = 0; i < kMaxPlayers; ++i) {
        if (links_[i].status.set && links_[i].address == from) {
            return PeerIx::FromIndex(i);
        }
    }
    return std::nullopt;
}

// A player's datagram under `session` (lock_ held): false when it is an earlier copy's. A new one is its copy's from now on,
// the one before it earlier (DC1 netplay_hold.cpp:374-377: a new session, the old side of the link closed); the session reads
// it in the datagrams' order (session::Lockstep::Pump), so what the earlier copy said before it (its Leave) comes first.
bool Endpoint::SessionLocked(PlayerNo from, std::uint32_t session) {
    Heard &heard = sessions_[from.row()];
    if (heard.now == session) {
        return true;
    }
    if (std::find(std::begin(heard.before), std::end(heard.before), session) != std::end(heard.before)) {
        return false;
    }
    if (heard.now != 0) {
        std::rotate(std::begin(heard.before), std::end(heard.before) - 1, std::end(heard.before));
        heard.before[0] = heard.now;
        ++counts_.restarts;
        coop::LogLine("transport: player %d's copy speaks under a new session (%08x, before %08x): a new copy at its address\n", from.number(),
                      static_cast<unsigned>(session), static_cast<unsigned>(heard.now));
    }
    heard.now = session;
    return true;
}

// (lock_ held) A copy whose address changed in play (its router started again, Wi-Fi to cable): its player's row takes the address it speaks
// from now. DC1 netplay_wire.cpp:2280-2287 (a Hello from an address nobody has names a player: the row is its); stricter here: only by the
// session its copy spoke under at that very row (Link::session), and never passed on, so a stranger, an earlier copy, one named gone
// (Gone) and the last holder of a seat given again (SetLink) stay strangers.
std::optional<PeerIx> Endpoint::MovedLocked(const wire::Header &h, const Address &from) {
    const std::optional<PeerIx> link = h.from && !h.relayed && h.session != 0 ? routes_[h.from->row()] : std::nullopt;
    if (!link || !links_[link->index()].status.set || links_[link->index()].session != h.session) {
        return std::nullopt;
    }
    links_[link->index()].address = from;
    ++counts_.moved;
    coop::LogLine("transport: player %d's copy speaks from a new address, %s: its link goes there now\n", h.from->number(), from.LogText().c_str());
    return link;
}

void Endpoint::Gone(PlayerNo player) {
    std::lock_guard<std::mutex> hold(lock_);
    if (const std::optional<PeerIx> link = routes_[player.row()]) {
        links_[link->index()].session = 0;
    }
}

std::uint32_t NewSession() {
    std::random_device device; // (no static: a generator of its own each time, seeded by the system)
    const auto         clock = static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    std::uint32_t      session = 0;
    while (session == 0) {
        session = static_cast<std::uint32_t>(device()) ^ clock;
    }
    return session;
}

void Endpoint::Queue(const wire::Datagram &datagram, std::optional<PeerIx> link, const Address &from) {
    std::lock_guard<std::mutex> hold(queue_lock_);
    const bool stranger = !link;
    if (stranger && stranger_bytes_ + datagram.size() > kStrangersMax) {
        std::lock_guard<std::mutex> count(lock_);
        if (counts_.strangers_dropped++ % 1000 == 0) {
            coop::LogLine("transport: %zu bytes of strangers' unread by the game: one of theirs dropped (%lld so far)\n", stranger_bytes_, counts_.strangers_dropped);
        }
        return;
    }
    if (!stranger && queued_bytes_ + datagram.size() > kQueueMax) {
        std::lock_guard<std::mutex> count(lock_);
        if (counts_.overflow++ % 1000 == 0) {
            coop::LogLine("transport: %zu bytes unread by the game: a datagram dropped (%lld so far)\n", queued_bytes_, counts_.overflow);
        }
        return;
    }
    (stranger ? stranger_bytes_ : queued_bytes_) += datagram.size();
    queue_.push_back(Received{datagram, link, from, Now()});
}

std::optional<Received> Endpoint::Receive() {
    stepped_ms_.store(Now());
    std::lock_guard<std::mutex> hold(queue_lock_);
    if (queue_.empty()) {
        return std::nullopt;
    }
    std::optional<Received> next(std::move(queue_.front()));
    queue_.pop_front();
    (!next->link ? stranger_bytes_ : queued_bytes_) -= next->datagram.size();
    return next;
}

// Whether a kind is a word of its copy's game thread, so its game goes on; the others are its reader thread's, or a log's.
constexpr bool GameSends(wire::Kind kind) {
    return kind != wire::Kind::kProbeAnswer && kind != wire::Kind::kBeat && kind != wire::Kind::kRest && kind != wire::Kind::kOfferPiece && !wire::LogKind(kind);
}

// A datagram from a link, counted, and the gap since its last one learned (LinkStatus): the longest of each block of kGapBlockMs.
void Endpoint::Learn(LinkStatus &status, long long now, bool game) {
    if (game) {
        status.last_game_ms = now;
        status.loads = false;
    }
    if (status.first_heard_ms < 0) {
        status.first_heard_ms = now;
        status.gap_block_ms = now;
    } else {
        if (now - status.gap_block_ms >= LinkStatus::kGapBlockMs) { // (a block with nothing heard in it: no gap before)
            status.gap_most_before = now - status.gap_block_ms < 2 * LinkStatus::kGapBlockMs ? status.gap_most : 0;
            status.gap_most = 0;
            status.gap_block_ms = now;
        }
        status.gap_most = std::max(status.gap_most, now - status.last_heard_ms);
    }
    ++status.heard;
    status.last_heard_ms = now;
}

// One datagram as the reader took it: checked, passed on by its header, answered if it is a probe, queued if it is for
// this copy. All of it on the reader thread: a copy whose game thread is in a load still passes on and still answers.
void Endpoint::Handle(const unsigned char *data, std::size_t size, const Address &from) {
    const std::optional<wire::Datagram> datagram = wire::Datagram::Parse(data, size);
    std::optional<PeerIx>               link;
    {
        std::lock_guard<std::mutex> hold(lock_);
        if (cut_until_ms_ >= 0 && !cut_sends_only_ && Now() < cut_until_ms_) { // (a test's pulled cable: Cut; nothing heard, nothing learned)
            ++counts_.cut_drop;
            return;
        }
        ++counts_.heard;
        const auto refuse = [&](const char *name, long long value) {
            ++counts_.refused;
            wire::Refused("a datagram", size, name, value);
        };
        if (!datagram) {
            ++counts_.refused; // (Parse said which field)
            return;
        }
        const wire::Header &h = datagram->header();
        if (h.kind == wire::Kind::kHelloAsk) {
            // Answered here, to anyone, with the same bytes for every asker: nothing of the asker is kept (C5), and a host
            // whose game thread is loading answers all the same.
            if (h.from || !h.to.empty() || h.relayed) {
                return refuse("a hello ask names a player", h.from ? h.from->number() : h.to.bits());
            }
            const std::optional<wire::HelloAsk> ask = wire::ReadHelloAsk(*datagram);
            if (!ask) {
                ++counts_.refused;
                return;
            }
            const bool not_yet = hello_.empty() && hello_comes_;
            const std::optional<wire::Datagram> answer =
                hello_.empty() && !not_yet ? std::nullopt : wire::BuildHelloAnswer(ask->nonce, hello_.data(), hello_.size());
            if (!answer || answer->size() > size) {
                ++counts_.hello_unanswered;
                return;
            }
            SendLocked(from, *answer);
            ++(not_yet ? counts_.hello_not_yet : counts_.hello_answers);
            return;
        }
        link = LinkOfLocked(from);
        link = link ? link : MovedLocked(h, from);
        if (!link) {
            // A stranger: no row holds its address, so it speaks for no player and is passed on to none.
            if (h.from || !h.to.empty() || h.relayed) {
                return refuse("a stranger names a player", h.from ? h.from->number() : h.to.bits());
            }
            // A friend with no seat yet asks whether the host is there: only the game thread gives a seat, and it may be in a movie or a
            // load. Answered here with no more bytes than were asked, nothing of the asker kept, as the hello ask above.
            if (h.kind == wire::Kind::kProbe && takes_friends_.load()) {
                const std::optional<wire::Probe>    probe = wire::ReadProbe(*datagram);
                const std::optional<wire::Datagram> answer =
                    probe ? wire::BuildProbe(wire::Kind::kProbeAnswer, std::nullopt, AnswerLocked(*probe)) : std::nullopt;
                if (!answer || answer->size() > size) {
                    ++counts_.refused;
                    return;
                }
                SendLocked(from, *answer);
                ++counts_.stranger_answers;
                return;
            }
        } else {
            Link &row = links_[link->index()];
            if (!wire::LogKind(h.kind)) { // (a copy's log moving is no sign that its game does)
                Learn(row.status, Now(), !h.relayed && GameSends(h.kind)); // (one passed on: its reader thread's doing)
            }
            // A link speaks only for the players this copy reaches by it.
            if (h.from && routes_[h.from->row()] != link) {
                return refuse("from, a player not on this link", h.from->number());
            }
            // ... and for its copy under its session now: an earlier copy's datagram still on its way is refused (s7-join-edges)
            if (h.from && h.session != 0 && !SessionLocked(*h.from, h.session)) {
                return refuse("an earlier copy's session", h.session);
            }
            if (h.from && !h.relayed) {
                row.session = h.session; // (its own copy's word: what a new address of it is known by, MovedLocked)
            }
            if (h.from) { // (how its player is heard behind a relay: StatusTo)
                LinkStatus &behind = behind_[h.from->row()];
                if (!h.relayed) {
                    behind = LinkStatus{};
                } else if (!wire::LogKind(h.kind)) {
                    behind.set = true;
                    Learn(behind, Now(), GameSends(h.kind));
                }
            }
            const wire::PlayerSet rest = h.to.Without(own_);
            if (!rest.empty() && h.relayed) {
                return refuse("passed on twice", rest.bits());
            }
            for (int i = 0; i < kMaxPlayers && !rest.empty(); ++i) {
                const std::optional<PeerIx> out = PeerIx::FromIndex(i);
                wire::PlayerSet             reached;
                for (PlayerNo player : AllPlayers()) {
                    if (rest.Has(player) && routes_[player.row()] == out) {
                        reached = reached.With(wire::PlayerSet::Of(player));
                    }
                }
                if (reached.empty()) {
                    continue;
                }
                if (out == link || !links_[i].status.set) {
                    ++counts_.no_route; // (back down the link it came by, or a row since forgotten)
                    continue;
                }
                SendLocked(links_[i].address, datagram->Relayed(reached));
                ++counts_.passed_on;
            }
            for (PlayerNo player : AllPlayers()) {
                if (rest.Has(player) && !routes_[player.row()]) {
                    ++counts_.no_route;
                }
            }
            // (one naming this copy's player came through a relay: answered to its asker the same way)
            const bool through = h.from && !h.to.Only(own_).empty();
            if ((h.to.empty() || through) && (h.kind == wire::Kind::kProbe || h.kind == wire::Kind::kProbeAnswer)) {
                const std::optional<wire::Probe> probe = wire::ReadProbe(*datagram);
                if (!probe) {
                    ++counts_.refused;
                } else if (h.kind == wire::Kind::kProbeAnswer) {
                    LinkStatus &asked = through && h.relayed ? behind_[h.from->row()] : row.status;
                    ++asked.answers;
                    asked.last_answer_ms = Now();
                    asked.last_answer = probe->nonce;
                    asked.last_game_ms = std::max(asked.last_game_ms, Now() - static_cast<long long>(probe->stood_ms));
                    asked.loads = probe->loads;
                } else if (const std::optional<wire::Datagram> answer =
                               through ? wire::BuildProbe(wire::Kind::kProbeAnswer, FirstOwnLocked(), AnswerLocked(*probe), wire::PlayerSet::Of(*h.from))
                                       : wire::BuildProbe(wire::Kind::kProbeAnswer, std::nullopt, AnswerLocked(*probe))) {
                    SendLocked(row.address, *answer);
                }
                return;
            }
            if (!h.to.empty() && h.to.Only(own_).empty()) {
                return; // (for players elsewhere only: passed on above)
            }
            if (h.kind == wire::Kind::kBeat) { // (heard above, as any datagram; its game goes on only as long ago as it says)
                const std::optional<wire::Probe> beat = h.from ? wire::ReadProbe(*datagram) : std::nullopt;
                if (!beat) {
                    ++counts_.refused;
                    return;
                }
                LinkStatus     &said = h.relayed ? behind_[h.from->row()] : row.status;
                const long long stood = static_cast<long long>(beat->stood_ms);
                said.last_game_ms = std::max(said.last_game_ms, Now() - stood);
                said.loads = beat->loads;
                return; // (the reader thread's alone: a game thread that stands finds no pile of them)
            }
        }
    }
    // (a log's are the kLog duty's alone: a game thread in a load would leave them filling the queue its frames wait in)
    if (link) {
        std::lock_guard<std::mutex> hold(answer_lock_);
        if (std::ranges::any_of(takers_, [&](const auto &taker) { return taker.second(Received{*datagram, link, from}); })) {
            return;
        }
    }
    if (!wire::LogKind(datagram->header().kind)) {
        Queue(*datagram, link, from);
    }
    if (link) {
        std::lock_guard<std::mutex> hold(answer_lock_);
        for (const std::function<void(const Received &)> &answer : answers_) {
            if (answer) {
                answer(Received{*datagram, link, from});
            }
        }
    }
}

void Endpoint::SetAnswer(Duty duty, std::function<void(const Received &)> answer) {
    std::lock_guard<std::mutex> hold(answer_lock_);
    answers_[static_cast<int>(duty)] = std::move(answer);
}

void Endpoint::SetTaker(const void *whose, std::function<bool(const Received &)> taker) {
    std::lock_guard<std::mutex> hold(answer_lock_);
    std::erase_if(takers_, [&](const auto &had) { return had.first == whose; });
    if (taker) {
        takers_.emplace_back(whose, std::move(taker));
    }
}

void Endpoint::NoOneAt(const Address &port) {
    std::lock_guard<std::mutex> hold(lock_);
    ++counts_.resets;
    const std::optional<PeerIx> closed = LinkOfLocked(port);
    for (Link &row : links_) {
        if (closed && &row == &links_[closed->index()]) {
            ++row.status.resets;
        }
    }
}

void Endpoint::Run() {
    std::vector<unsigned char> buffer(65536);
    bool                       deaf = false; // (frozen: no datagram is waited for)
    while (!stop_.load()) {
        // (a test's frozen copy: Freeze; or a program that reports its crash: as silent as one that is gone)
        if (Now() < frozen_until_ms_.load() || g_crashed.load()) {
            if (!deaf) {
                deaf = true;
                clock_->Listening(here_, false);
            }
            clock_->SleepMs(1);
            continue;
        }
        if (deaf) {
            deaf = false;
            clock_->Listening(here_, true);
        }
        bool shaping;
        {
            std::lock_guard<std::mutex> hold(lock_);
            shaping = shape_.on();
            if (shaping) {
                ReleaseLocked(); // (the shaping's held datagrams go as they fall due: this thread runs every ms or two)
            }
        }
        int read = 0;
        for (; read < 512; ++read) {
            SockAddr  from{};
            int       from_size = sizeof from;
            const int got = recvfrom(socket_, buffer.data(), static_cast<int>(buffer.size()), 0, &from, &from_size);
            if (got < 0) {
                // The system's word that a datagram this socket sent found no one at its port: the copy there is gone. Its
                // `from` is that port's address, so the word is that link's alone (DC1 DCO-334: a peer's own port word), one
                // the system gives no address with is no link's. For the session's drop question; the next read goes on.
                if (WSAGetLastError() != kConnReset) {
                    break;
                }
                NoOneAt(FromSystem(from));
                continue;
            }
            clock_->Taken(here_);
            if (!TakeOutside(buffer.data(), static_cast<std::size_t>(got), FromSystem(from))) {
                Handle(buffer.data(), static_cast<std::size_t>(got), FromSystem(from));
            }
        }
        StunStep();
        Beat();
        if (read == 0) {
            if (clock_->Emulated()) {
                clock_->IdleMs(shaping ? 1 : 5, here_); // (a test's clock, the real one's waits: time passes only as its threads sleep on it)
            } else {
                CoopPollFd fd{socket_, 0x0100, 0}; // POLLRDNORM
                WSAPoll(&fd, 1, shaping ? 1 : 5);
            }
        }
    }
    reader_over_ = true;
    clock_->Leave(); // (entered by Open)
}

} // namespace coop::transport
