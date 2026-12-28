// offer.cpp: the one way in's offer (offer.hpp). Jep, 2026-12-10.
#include "coop/session/offer.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <utility>

#include "coop/transport/socket.hpp"
#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"

namespace coop::session {
namespace {

constexpr long long kHave = -2;                 // a piece here (Arrival's piece_asked_ms_)
constexpr Tick      kMaxTick = INT64_MAX / 2;
// A piece's own fields before what it carries: number, what, at; then the head, or a count, or the log's newest frame.
constexpr std::size_t kPieceFixed = 4 + 1 + 8;

std::optional<PlayerNo> FirstOf(wire::PlayerSet set) {
    for (PlayerNo player : AllPlayers()) {
        if (set.Has(player)) {
            return player;
        }
    }
    return std::nullopt;
}

void WriteGroup(wire::Writer &w, const Group &group) {
    w.put(group.in.bits());
    w.put(static_cast<std::uint8_t>(group.leader ? group.leader->number() : 0));
    for (Tick from : group.pads_from) {
        w.put(from);
    }
}

Group ReadGroup(wire::Reader &r) {
    Group                                 group;
    const std::optional<wire::PlayerSet> in = wire::PlayerSet::FromBits(r.take<std::uint8_t>("group in"));
    r.fits(in.has_value(), "group in", 0);
    group.in = in.value_or(wire::PlayerSet());
    const int leader = r.within(r.take<std::uint8_t>("group leader"), 0, kMaxPlayers, "group leader");
    group.leader = leader > 0 ? PlayerNo::FromNumber(leader) : std::nullopt;
    r.fits(group.leader.has_value() == !group.in.empty() && (!group.leader || group.in.Has(*group.leader)), "group leader", leader);
    for (PlayerNo player : AllPlayers()) {
        Tick &from = group.pads_from[player.row()];
        from = r.within(r.take<Tick>("group pads_from"), 0, kMaxTick, "group pads_from");
        r.fits(group.in.Has(player) || from == 0, "group pads_from", from); // (0 for one not in: members.hpp)
    }
    return group;
}

void WriteHead(wire::Writer &w, const OfferHead &head) {
    w.put(static_cast<std::uint8_t>(head.arriver ? head.arriver->number() : 0));
    w.put(head.from);
    w.put(head.pads_from);
    w.put(head.anchor_bytes);
    w.put(static_cast<std::uint8_t>(head.state ? 1 : 0));
    w.put(static_cast<std::uint8_t>(head.by_pages ? 1 : 0));
    w.put(static_cast<std::uint8_t>(head.town ? 1 : 0));
    w.put(static_cast<std::uint8_t>(head.far ? 1 : 0));
    w.put(head.pages_bytes);
    w.put(static_cast<std::uint8_t>(head.in_now.bits()));
    WriteStanding(w, head.standing);
    WriteGroup(w, head.group);
    for (const FrameInput &input : head.before) {
        WriteFrameInput(w, input);
    }
}

OfferHead ReadHead(wire::Reader &r, std::uint32_t number) {
    OfferHead                     head;
    head.number = number;
    const std::optional<PlayerNo> arriver = PlayerNo::FromNumber(r.take<std::uint8_t>("head arriver"));
    r.fits(arriver.has_value(), "head arriver", 0);
    head.arriver = arriver;
    head.from = r.within(r.take<Tick>("head from"), 0, kMaxTick, "head from");
    head.pads_from = r.within(r.take<Tick>("head pads_from"), 1, kMaxTick, "head pads_from");
    head.anchor_bytes = static_cast<std::uint32_t>(r.within(r.take<std::uint32_t>("head anchor bytes"), 0, kMaxAnchorBytes, "head anchor bytes"));
    head.state = r.within(r.take<std::uint8_t>("head state"), 0, 1, "head state") != 0;
    head.by_pages = r.within(r.take<std::uint8_t>("head by pages"), 0, 1, "head by pages") != 0;
    head.town = r.within(r.take<std::uint8_t>("head town"), 0, 1, "head town") != 0;
    head.far = r.within(r.take<std::uint8_t>("head far"), 0, 1, "head far") != 0;
    head.pages_bytes = static_cast<std::uint32_t>(r.within(r.take<std::uint32_t>("head pages bytes"), 0, kMaxAnchorBytes, "head pages bytes"));
    const std::optional<wire::PlayerSet> in_now = wire::PlayerSet::FromBits(r.take<std::uint8_t>("head in now"));
    r.fits(in_now.has_value(), "head in now", 0);
    head.in_now = in_now.value_or(wire::PlayerSet());
    head.standing = ReadStanding(r);
    r.fits(head.state || !head.by_pages, "head by pages", 1);
    r.fits(!head.town || (!head.state && head.anchor_bytes > 0), "head town", 1);
    r.fits((head.by_pages && head.anchor_bytes > 0) || head.pages_bytes == 0, "head pages bytes", head.pages_bytes); // (asked by its list)
    head.group = ReadGroup(r);
    r.fits(!head.town || (arriver && !head.group.in.Has(*arriver)), "head town: its arriver in the group", 0);
    for (FrameInput &input : head.before) {
        input = ReadFrameInput(r);
    }
    if (head.anchor_bytes == 0) { // (its anchor to come: nothing of one said)
        r.fits(head.from == 0 && head.group.in.empty(), "head with no anchor", head.from);
        r.fits(std::all_of(std::begin(head.before), std::end(head.before), [](const FrameInput &input) { return input == FrameInput{}; }),
               "head with no anchor", 0);
    } else if (arriver && head.group.in.Has(*arriver) && head.pads_from <= head.from) {
        // its In taken before F (made before the anchor): the one in force at F
        r.fits(head.pads_from == head.group.pads_from[arriver->row()], "head pads_from", head.pads_from);
    } else { // its In rides a frame after F: a fresh arriver's, or a member's in at F that comes back (s7-drop-hold's held
             // member, its out and In on one frame; s7-join-edges: one that left, its In again), so in the table at F or not
        r.fits(head.pads_from > head.from, "head pads_from", head.pads_from);
    }
    return head;
}

std::size_t LoggedBytes(const LoggedFrame &frame) {
    std::size_t size = 8 + 1;
    for (PlayerNo player : AllPlayers()) {
        if (frame.counted.Has(player)) {
            size += FrameInputBytes() + 1;
            for (const Command &command : frame.commands[player.row()]) {
                size += 2 + command.size();
            }
        }
    }
    return size;
}

void WriteLogged(wire::Writer &w, const LoggedFrame &frame) {
    w.put(frame.frame);
    w.put(frame.counted.bits());
    for (PlayerNo player : AllPlayers()) {
        if (frame.counted.Has(player)) {
            WriteFrameInput(w, frame.inputs[player.row()]);
            w.put(static_cast<std::uint8_t>(frame.commands[player.row()].size()));
            for (const Command &command : frame.commands[player.row()]) {
                WriteCommand(w, command);
            }
        }
    }
}

LoggedFrame ReadLogged(wire::Reader &r) {
    LoggedFrame frame;
    frame.frame = r.within(r.take<Tick>("logged frame"), 0, kMaxTick, "logged frame");
    const std::optional<wire::PlayerSet> counted = wire::PlayerSet::FromBits(r.take<std::uint8_t>("logged counted"));
    r.fits(counted.has_value(), "logged counted", 0);
    frame.counted = counted.value_or(wire::PlayerSet());
    for (PlayerNo player : AllPlayers()) {
        if (!frame.counted.Has(player) || !r.ok()) {
            continue;
        }
        frame.inputs[player.row()] = ReadFrameInput(r);
        const int n = r.within(r.take<std::uint8_t>("logged commands"), 0, kLogCommandsMost, "logged commands");
        for (int c = 0; c < n && r.ok(); ++c) {
            if (std::optional<Command> command = ReadCommand(r)) {
                frame.commands[player.row()].push_back(*command);
            }
        }
    }
    return frame;
}

} // namespace

#include "coop/session/offer_words.ipp"
#include "coop/session/offer_pages.ipp"

// ---- the leader's copy ----

Offers::Offers(transport::Endpoint &endpoint, wire::PlayerSet own, wire::PlayerSet session)
    : endpoint_(endpoint), own_(own), session_(session) {
    endpoint_.SetAnswer(transport::Endpoint::Duty::kOffer, [this](const transport::Received &received) { Answer(received); });
}

Offers::~Offers() {
    endpoint_.SetAnswer(transport::Endpoint::Duty::kOffer, nullptr); // (returns after any answer running: none after it)
}

void Offers::Anchor(std::vector<unsigned char> bytes, const LoggedFrame &first, const Group &group, const FrameInput (&before)[kMaxPlayers]) {
    const Tick from = first.frame;
    auto       anchored = std::make_shared<Anchored>();
    anchored->bytes = std::move(bytes);
    anchored->from = from;
    anchored->group = group;
    std::copy(std::begin(before), std::end(before), std::begin(anchored->before));
    std::lock_guard<std::mutex> hold(lock_);
    if (!log_.empty() && log_.back().frame == from) { // (its frame logged as it was taken, before the anchor: the same frame)
        log_.back() = first;
    } else {
        if (!log_.empty() && log_.back().frame != from - 1) { // (frames logged past it, or a gap: none of them is this anchor's)
            coop::LogLine("session: offers: an anchor at frame %lld with frames logged through %lld: the log begins again\n",
                          static_cast<long long>(from), static_cast<long long>(log_.back().frame));
            log_.clear();
        }
        log_.push_back(first);
    }
    anchor_ = std::move(anchored);
    ++counts_.anchors;
    for (std::optional<Made> &made : made_) { // an offer made before any anchor takes this one (its head says it when asked again)
        if (made && !made->anchor && !made->coming) {
            made->anchor = anchor_;
            Bind(made->head, *anchor_);
            coop::LogLine("session: offers: offer %u to player %d takes the anchor of frame %lld\n", made->head.number,
                          made->head.arriver ? made->head.arriver->number() : 0, static_cast<long long>(from));
        }
    }
    TrimLocked();
}

std::optional<Tick> Offers::AnchorFrom() const {
    std::lock_guard<std::mutex> hold(lock_);
    return anchor_ ? std::optional<Tick>(anchor_->from) : std::nullopt;
}

void Offers::Log(const LoggedFrame &frame) {
    std::lock_guard<std::mutex> hold(lock_);
    const std::optional<Tick> oldest = OldestLocked();
    if (!oldest || frame.frame < *oldest || (anchor_ && frame.frame == anchor_->from)) { // (the anchor's own frame came with it)
        return;
    }
    const Tick want = log_.empty() ? *oldest : log_.back().frame + 1;
    if (frame.frame != want) { // (the frames come in order, each once: a gap is a bug of the caller's, said, and the log ends)
        coop::LogLine("session: offers: frame %lld logged where %lld was next: no frame is logged until the next anchor\n",
                      static_cast<long long>(frame.frame), static_cast<long long>(want));
        anchor_.reset();
        log_.clear();
        return;
    }
    log_.push_back(frame);
}

std::vector<PlayerNo> Offers::Waiting() const {
    std::lock_guard<std::mutex> hold(lock_);
    std::vector<PlayerNo>       waiting;
    for (PlayerNo player : AllPlayers()) {
        if (waiting_[player.row()] && !made_[player.row()]) {
            waiting.push_back(player);
        }
    }
    return waiting;
}

void Offers::StandsInGroup(PlayerNo player, std::uint32_t session) {
    std::lock_guard<std::mutex> hold(lock_);
    const AskSays              &said = said_[player.row()];
    if (waiting_[player.row()] && !made_[player.row()] && said.session == session && said.standing.count == 0) {
        waiting_[player.row()] = false;
        coop::LogLine("session: offers: player %d stands in a group by now: its first ask is over\n", player.number());
    }
}

// The head's anchor part from an anchor: its frame, its size, the table in force there and the inputs before it.
void Offers::Bind(OfferHead &head, const Anchored &anchor) {
    head.from = anchor.from;
    head.anchor_bytes = static_cast<std::uint32_t>(anchor.bytes.size());
    head.group = anchor.group;
    std::copy(std::begin(anchor.before), std::end(anchor.before), std::begin(head.before));
}

OfferHead Offers::Make(PlayerNo arriver, Tick pads_from, wire::PlayerSet in_now, bool far) {
    std::lock_guard<std::mutex> hold(lock_);
    OfferHead                   head;
    head.number = ++numbers_;
    head.arriver = arriver;
    head.pads_from = pads_from;
    head.in_now = in_now;
    head.far = far;
    if (anchor_) {
        Bind(head, *anchor_);
    }
    made_[arriver.row()] = Made{head, anchor_};
    waiting_[arriver.row()] = false;
    ++counts_.made;
    SendHeadLocked(arriver);
    return head;
}

void Offers::SendHeadLocked(PlayerNo arriver) {
    OfferPiece piece;
    piece.number = made_[arriver.row()]->head.number;
    piece.what = OfferWhat::kHead;
    piece.head = made_[arriver.row()]->head;
    piece.head.standing = standing_;
    SendLocked(arriver, piece);
}

OfferHead Offers::MakeState(PlayerNo arriver, Tick pads_from, Tick from, const Group &group, const FrameInput (&before)[kMaxPlayers], bool by_pages, bool far) {
    std::lock_guard<std::mutex> hold(lock_);
    auto                        coming = std::make_shared<Anchored>();
    coming->from = from;
    coming->group = group;
    std::copy(std::begin(before), std::end(before), std::begin(coming->before));
    OfferHead head;
    head.number = ++numbers_;
    head.arriver = arriver;
    head.pads_from = pads_from;
    head.in_now = group.in;
    head.state = true;
    head.by_pages = by_pages;
    head.far = far;
    made_[arriver.row()] = Made{head, nullptr, std::move(coming)};
    waiting_[arriver.row()] = false;
    ++counts_.made;
    SendHeadLocked(arriver);
    return head;
}

void Offers::StateBytes(PlayerNo arriver, std::uint32_t number, std::vector<unsigned char> bytes) {
    std::lock_guard<std::mutex> hold(lock_);
    std::optional<Made>        &made = made_[arriver.row()];
    if (!made || made->head.number != number || !made->coming || bytes.empty() || bytes.size() > kMaxAnchorBytes) {
        return;
    }
    made->coming->bytes = std::move(bytes);
    made->anchor = std::move(made->coming);
    Bind(made->head, *made->anchor);
    SendHeadLocked(arriver);
}

OfferHead Offers::MakeTown(PlayerNo arriver, Tick from, const Group &group, std::vector<unsigned char> bytes, bool far) {
    std::lock_guard<std::mutex> hold(lock_);
    auto                        anchored = std::make_shared<Anchored>();
    anchored->bytes = std::move(bytes);
    anchored->from = from;
    anchored->group = group;
    OfferHead head;
    head.number = ++numbers_;
    head.arriver = arriver;
    head.pads_from = from + 1; // (a word of the head's alone: its own group's frames are its own, StartInTown)
    head.in_now = group.in;
    head.town = true;
    head.far = far;
    Bind(head, *anchored);
    made_[arriver.row()] = Made{head, std::move(anchored)};
    waiting_[arriver.row()] = false;
    ++counts_.made;
    SendHeadLocked(arriver);
    return head;
}

std::uint64_t Offers::PlaceOf(PlayerNo arriver) const {
    std::lock_guard<std::mutex> hold(lock_);
    return place_[arriver.row()];
}

std::uint32_t Offers::ArrivalOf(PlayerNo arriver) const {
    std::lock_guard<std::mutex> hold(lock_);
    return arrival_[arriver.row()];
}

bool CountsAsRefused(LetGo let_go, OutWhy out) {
    const bool differed = out == OutWhy::kCatchUp && !SwitchOn(TestSwitch::kDriftUncounted);
    return let_go == LetGo::kRefused || (let_go == LetGo::kOver && (differed || SwitchOn(TestSwitch::kFlickerRefuses)));
}

LetGo Offers::TakeLetGo(PlayerNo arriver) {
    std::lock_guard<std::mutex> hold(lock_);
    return std::exchange(let_go_[arriver.row()], LetGo::kNone);
}

void Offers::Done(PlayerNo arriver) {
    std::lock_guard<std::mutex> hold(lock_);
    made_[arriver.row()].reset();
    waiting_[arriver.row()] = false;
    TrimLocked();
}

void Offers::Drop() {
    std::lock_guard<std::mutex> hold(lock_);
    if (!anchor_ || std::any_of(std::begin(made_), std::end(made_), [](const std::optional<Made> &made) { return made.has_value(); })) {
        return;
    }
    coop::LogLine("session: offers: the anchor of frame %lld let go (no anchor wanted), and %zu logged frames\n",
                  static_cast<long long>(anchor_->from), log_.size());
    anchor_.reset();
    TrimLocked();
}

bool GivesUp(const wire::Datagram &datagram) {
    const auto given = [](wire::Reader reader) {
        const std::optional<OfferPiece> piece = ReadOfferPiece(reader);
        return piece && piece->what == OfferWhat::kGivenUp;
    };
    if (datagram.header().kind == wire::Kind::kCtl) {
        wire::Reader                    reader = datagram.payload("control word");
        const std::optional<CtlMessage> word = ReadCtl(reader);
        return word && word->kind == wire::Kind::kOfferPiece && given(wire::Reader("offer piece", word->bytes.data(), word->bytes.size()));
    }
    return datagram.header().kind == wire::Kind::kOfferPiece && given(datagram.payload("offer piece"));
}

void Offers::GiveUp(Ctl &ctl) {
    std::lock_guard<std::mutex> hold(lock_);
    given_up_ = true;
    for (PlayerNo player : AllPlayers()) {
        if (made_[player.row()] || waiting_[player.row()]) {
            OfferPiece piece;
            piece.number = made_[player.row()] ? made_[player.row()]->head.number : 1; // (an ask with no offer yet: any number)
            piece.what = OfferWhat::kGivenUp;
            piece.leaving = own_;
            unsigned char buffer[64];
            wire::Writer  w(buffer);
            WriteOfferPiece(w, piece);
            ctl.Say(wire::PlayerSet::Of(player), wire::Kind::kOfferPiece, w);
            ++counts_.pieces;
            coop::LogLine("session: offers: player %d told this copy gives its offer up (its players leave)\n", player.number());
        }
    }
}

std::optional<OfferHead> Offers::Offered(PlayerNo arriver) const {
    std::lock_guard<std::mutex> hold(lock_);
    return made_[arriver.row()] ? std::optional<OfferHead>(made_[arriver.row()]->head) : std::nullopt;
}

Offers::Counts Offers::counts() const {
    std::lock_guard<std::mutex> hold(lock_);
    Counts counts = counts_;
    counts.log_frames = log_.size();
    counts.anchor_bytes = anchor_ ? anchor_->bytes.size() : 0;
    return counts;
}

std::optional<Tick> Offers::OldestLocked() const {
    std::optional<Tick> oldest = anchor_ ? std::optional<Tick>(anchor_->from) : std::nullopt;
    for (const std::optional<Made> &made : made_) { // (a town's reads no log)
        if (const Anchored *one = !made || made->head.town ? nullptr : made->anchor ? made->anchor.get() : made->coming.get(); one != nullptr) {
            oldest = std::min(oldest.value_or(one->from), one->from);
        }
    }
    return oldest;
}

// The log from the oldest frame an anchor in use comes before (this copy's newest, or an offer's).
void Offers::TrimLocked() {
    const std::optional<Tick> oldest = OldestLocked();
    if (!oldest) {
        log_.clear();
        return;
    }
    while (!log_.empty() && log_.front().frame < *oldest) {
        log_.pop_front();
    }
}

void Offers::SendLocked(PlayerNo to, const OfferPiece &piece) {
    const std::optional<PlayerNo> from = FirstOf(own_);
    unsigned char                 buffer[wire::kMaxPayload];
    wire::Writer                  w(buffer);
    if (!from || !WriteOfferPiece(w, piece)) {
        coop::LogLine("session: offers: a piece for player %d not sent (it does not fit: a bug of its sum)\n", to.number());
        return;
    }
    endpoint_.SendToPlayers(wire::Kind::kOfferPiece, *from, wire::PlayerSet::Of(to), w.data(), w.size());
    ++counts_.pieces;
}

void Offers::Answer(const transport::Received &received) {
    const wire::Header &h = received.datagram.header();
    if (h.kind != wire::Kind::kOfferAsk) {
        return;
    }
    std::lock_guard<std::mutex> hold(lock_);
    wire::Reader                reader = received.datagram.payload("offer ask");
    const std::optional<OfferAsk> ask = ReadOfferAsk(reader);
    if (!ask || !h.from || !session_.Has(*h.from) || own_.Has(*h.from)) {
        ++counts_.refused;
        return;
    }
    const PlayerNo       asker = *h.from;
    std::optional<Made> &made = made_[asker.row()];
    if (given_up_) { // (its players leave: every ask answered so, whatever it asks)
        OfferPiece piece;
        piece.number = ask->number != 0 ? ask->number : 1;
        piece.what = OfferWhat::kGivenUp;
        piece.leaving = own_;
        SendLocked(asker, piece);
        ++counts_.asks;
        return;
    }
    if (ask->number == 0) { // an offer, please: noted for the game thread, or the one made said again (its head lost)
        if (made && ask->refused == made->head.number) { // (its state did not go in there, or that arrival is over: another)
            made.reset();
            let_go_[asker.row()] = ask->over ? LetGo::kOver : LetGo::kRefused;
            TrimLocked();
        }
        place_[asker.row()] = ask->place;
        arrival_[asker.row()] = ask->arrival;
        if (AskSays &said = said_[asker.row()]; said.session != h.session || ask->standing.count > said.standing.count) { // (an ask may come after a later one)
            said = AskSays{h.session, ask->standing};
        }
        if (made) {
            SendHeadLocked(asker);
        } else if (!std::exchange(waiting_[asker.row()], true)) { // (once an ask: it is sent again till it is answered)
            coop::LogLine("session: offers: player %d's copy asks to come in (arrival %u): noted\n", asker.number(), static_cast<unsigned>(ask->arrival));
        }
        ++counts_.asks;
        return;
    }
    if (!made || made->head.number != ask->number) {
        OfferPiece piece;
        piece.number = ask->number;
        piece.what = OfferWhat::kGone;
        piece.at = ask->at;
        SendLocked(asker, piece);
        ++counts_.gone;
        return;
    }
    if (!made->anchor && ask->what != OfferWhat::kHead) { // (its anchor to come: nothing of it is asked before its head says it)
        ++counts_.refused;
        return;
    }
    OfferPiece piece;
    piece.number = ask->number;
    piece.what = ask->what;
    piece.at = ask->at;
    switch (ask->what) {
        case OfferWhat::kNeed: // (answered with the head: it says the pages once they are packed)
            if (!NeedLocked(*made, *ask)) {
                ++counts_.refused;
                return;
            }
            piece.what = OfferWhat::kHead;
            piece.at = 0;
            [[fallthrough]];
        case OfferWhat::kHead: piece.head = made->head; break;
        case OfferWhat::kPages:
        case OfferWhat::kAnchor: {
            const std::vector<unsigned char> &bytes = ask->what == OfferWhat::kPages ? made->pages : made->anchor->bytes;
            if (ask->at % static_cast<std::int64_t>(kOfferPieceBytes) != 0 || ask->at >= static_cast<std::int64_t>(bytes.size())) {
                ++counts_.refused;
                return;
            }
            const auto at = static_cast<std::size_t>(ask->at);
            piece.bytes.assign(bytes.begin() + static_cast<std::ptrdiff_t>(at),
                               bytes.begin() + static_cast<std::ptrdiff_t>(std::min(bytes.size(), at + kOfferPieceBytes)));
            break;
        }
        case OfferWhat::kFrames: {
            if (ask->at < made->head.from) {
                ++counts_.refused;
                return;
            }
            piece.logged_through = log_.empty() ? made->head.from - 1 : log_.back().frame;
            std::size_t used = kPieceFixed + 8 + 1;
            if (!log_.empty() && ask->at >= log_.front().frame) {
                for (auto i = static_cast<std::size_t>(ask->at - log_.front().frame);
                     i < log_.size() && piece.frames.size() < static_cast<std::size_t>(kLogFramesMost); ++i) {
                    const std::size_t size = LoggedBytes(log_[i]);
                    if (used + size > wire::kMaxPayload) {
                        break;
                    }
                    used += size;
                    piece.frames.push_back(log_[i]);
                }
            }
            break;
        }
        case OfferWhat::kGone:
        case OfferWhat::kGivenUp:
        case OfferWhat::kCount: ++counts_.refused; return;
    }
    SendLocked(asker, piece);
    ++counts_.asks;
}

// ---- the arriver's copy ----

Arrival::Arrival(transport::Endpoint &endpoint, PlayerNo own, wire::PlayerSet asked)
    : endpoint_(endpoint), own_(own), asked_(asked), heard_ms_(endpoint.Now()) {}

// An ask of its head goes to every copy it asks (none has sent a head yet); every other ask to the copy that sent it.
void Arrival::SendAsk(const OfferAsk &ask) {
    unsigned char buffer[64 + kNeedPieceBytes];
    wire::Writer  w(buffer);
    WriteOfferAsk(w, ask);
    const wire::PlayerSet to = server_ && ask.number != 0 ? wire::PlayerSet::Of(*server_) : asked_;
    endpoint_.SendToPlayers(wire::Kind::kOfferAsk, own_, to, w.data(), w.size());
    ++counts_.asks;
}

// The log's frames one ask's answer holds at least: every player counted, no command (a piece holds more when fewer count).
int Arrival::FramesPerAsk() const {
    const std::size_t frame = 8 + 1 + static_cast<std::size_t>(kMaxPlayers) * (FrameInputBytes() + 1);
    return std::max(1, static_cast<int>((wire::kMaxPayload - kPieceFixed - 8 - 1) / frame));
}

bool Arrival::Whole() const {
    return head_.has_value() && head_->anchor_bytes > 0 && pieces_left_ == 0 && (!head_->by_pages || pieces_of_ == OfferWhat::kPages);
}

void Arrival::Reset() {
    server_.reset(); // (an offer asked anew: of every copy it asks)
    head_.reset();
    head_asked_ms_ = -1;
    anchor_.clear();
    need_.clear();
    need_said_ms_ = -1;
    pages_.clear();
    pieces_of_ = OfferWhat::kAnchor;
    piece_asked_ms_.clear();
    piece_again_.clear();
    pieces_left_ = 0;
    first_piece_ms_ = -1;
    frames_asked_.clear();
    frames_again_.clear();
    frames_over_.clear();
    frames_.clear();
}

void Arrival::Refuse() {
    over_ = over_ && (!head_ || SwitchOn(TestSwitch::kOverKept)); // (what is refused now is this offer, not the one it was over with)
    refused_ = head_ ? head_->number : refused_;
    ++counts_.anew;
    Reset();
}

void Arrival::Ask() {
    const long long now = endpoint_.Now();
    first_ask_ms_ = first_ask_ms_ < 0 ? now : first_ask_ms_;
    if (given_up_ != End::kNone) {
        return;
    }
    if (now - heard_ms_ >= kArrivalSilentMs && !replaying_) { // (its asks unanswered a minute: a dead link, DC1's first wait)
        given_up_ = End::kSilent;
        coop::LogLine("session: arrival: nothing heard for %lld ms from the copies it asks: given up\n", now - heard_ms_);
        return;
    }
    if (!head_ || head_->anchor_bytes == 0) { // (no head; or one whose anchor is to come: its head asked again until it says one)
        if (head_asked_ms_ < 0 || now - head_asked_ms_ >= (head_ ? kAskAgainMs * 4 : kAskAgainMs)) {
            SendAsk(head_ ? OfferAsk{head_->number, OfferWhat::kHead, 0} : OfferAsk{0, OfferWhat::kHead, 0, place_, refused_, stands_by_, over_, 0, {}, standing_});
            head_asked_ms_ = now;
        }
        return;
    }
    SayNeed(now);
    // The anchor's pieces, then the log's frames, under the pace's window, each again once its answer is overdue; into silence
    // one again an overdue time (AskPace: DC1's piece sender; before, 32 out, each again every 60 ms whatever the round trip).
    if (head_->far && !SwitchOn(TestSwitch::kAsksUnpaced)) {
        pace_.Far();
    }
    pace_.Follow(now);
    pace_.Sample(); // (the answers since the last round: one sample)
    const long long overdue = pace_.OverdueMs();
    const bool      silent = pace_.Silent(now, first_piece_ms_);
    const auto      again = [&](bool asked_before) { // an ask again goes now (counted), or waits for the next probe
        if (!asked_before) {
            return true;
        }
        if (silent && !pace_.ProbeDue(now)) {
            return false;
        }
        if (silent) {
            pace_.Probed(now);
        }
        ++counts_.again;
        return true;
    };
    int  out = 0; // asks out (asked within the overdue time, not answered)
    bool lost = false;
    for (long long asked : piece_asked_ms_) {
        out += asked >= 0 && now - asked < overdue ? 1 : 0;
        lost = lost || (asked >= 0 && now - asked >= overdue);
    }
    for (std::size_t i = 0; i < piece_asked_ms_.size() && pieces_left_ > 0 && out < pace_.Window(); ++i) {
        long long &asked = piece_asked_ms_[i];
        if (asked == kHave || (asked >= 0 && now - asked < overdue) || !pace_.MayAsk(now) || !again(asked >= 0)) {
            continue;
        }
        pace_.Asked();
        piece_again_[i] = piece_again_[i] || asked >= 0;
        first_piece_ms_ = first_piece_ms_ < 0 ? now : first_piece_ms_;
        SendAsk(OfferAsk{head_->number, pieces_of_, static_cast<std::int64_t>(i * kOfferPieceBytes)});
        asked = now;
        ++out;
    }
    if (replaying_ && !frames_done_) {
        out = 0;
        for (auto it = frames_asked_.begin(); it != frames_asked_.end();) {
            if (it->first < next_out_) { // (handed out already)
                frames_again_.erase(it->first);
                frames_over_.insert(it->first);
                it = frames_asked_.erase(it);
            } else {
                out += now - it->second < overdue ? 1 : 0;
                lost = lost || now - it->second >= overdue;
                ++it;
            }
        }
        frames_over_.erase(frames_over_.begin(), frames_over_.upper_bound(next_out_ - kLogFramesMost)); // (nothing more in their answers)
        const int per = FramesPerAsk();
        for (Tick start = next_out_; start <= known_through_ + 1 && start < next_out_ + kKept && out < pace_.Window(); start += per) {
            if (frames_.count(start) != 0) {
                continue;
            }
            const auto asked = frames_asked_.find(start);
            if ((asked != frames_asked_.end() && now - asked->second < overdue) || !pace_.MayAsk(now) || !again(asked != frames_asked_.end())) {
                continue;
            }
            pace_.Asked();
            if (asked != frames_asked_.end()) {
                frames_again_.insert(start);
            }
            first_piece_ms_ = first_piece_ms_ < 0 ? now : first_piece_ms_;
            SendAsk(OfferAsk{head_->number, OfferWhat::kFrames, start});
            frames_asked_[start] = now;
            ++out;
        }
    }
    if (lost && !silent) {
        pace_.Lost(now); // (asks overdue while answers come: a lost datagram, the link full)
    }
}

void Arrival::Heard(const transport::Received &received) {
    const wire::Header &h = received.datagram.header();
    if (h.kind != wire::Kind::kOfferPiece) {
        return;
    }
    wire::Reader                    reader = received.datagram.payload("offer piece");
    const std::optional<OfferPiece> piece = ReadOfferPiece(reader);
    if (!piece || !h.from || !asked_.Has(*h.from) || (server_ && *h.from != *server_ && piece->what != OfferWhat::kGivenUp)) {
        ++counts_.refused;
        return;
    }
    heard_ms_ = endpoint_.Now();
    const bool      far = piece->what != OfferWhat::kHead && head_ && head_->far && received.at_ms >= 0;
    const long long came_ms = far ? received.at_ms : heard_ms_; // (far: as the reader thread read it, the link's time alone: AskPace::Follow)
    ++counts_.pieces;
    if (piece->what == OfferWhat::kGivenUp) { // (that copy's players leave: asked no more; its offer, if it served one, ended)
        leaving_ = leaving_.With(piece->leaving);
        asked_ = asked_.Without(piece->leaving.With(wire::PlayerSet::Of(*h.from)));
        const bool served = server_ && !asked_.Has(*server_);
        coop::LogLine("session: arrival: player %d's copy gives its offer up (its players leave)%s\n", h.from->number(),
                      asked_.empty() ? ": no copy left to ask, the arrival given up" : served ? ": asked of the others anew" : "");
        if (asked_.empty()) {
            given_up_ = End::kLeft;
        } else if (served && !replaying_) {
            ++counts_.anew;
            Reset();
        } else if (served) {
            frames_done_ = true;
        }
        return;
    }
    if (piece->what == OfferWhat::kHead) {
        const bool anchored_now = head_ && head_->anchor_bytes == 0 && piece->number == head_->number && piece->head.anchor_bytes > 0 &&
                                  piece->head.pads_from == head_->pads_from;
        if (head_ && piece->number == head_->number && piece->head.pages_bytes > 0 && !need_.empty() && pieces_of_ == OfferWhat::kAnchor) {
            PagesSaid(piece->head);
            return;
        }
        if ((head_ && !anchored_now) || piece->head.arriver != own_ || piece->number == refused_) {
            return; // (the head said again: the one held stands; or the one this copy refused)
        }
        head_ = piece->head;
        server_ = *h.from;
        server_session_ = h.session;
        if (head_->anchor_bytes == 0) {
            coop::LogLine("session: arrival: offer %u: own input from frame %lld, its anchor to come\n", head_->number,
                          static_cast<long long>(head_->pads_from));
            return;
        }
        Pieces(OfferWhat::kAnchor, head_->anchor_bytes);
        next_out_ = head_->from;
        known_through_ = head_->from - 1;
        coop::LogLine("session: arrival: offer %u: frame %lld, own input from frame %lld, %s %u bytes\n", head_->number,
                      static_cast<long long>(head_->from), static_cast<long long>(head_->pads_from), head_->by_pages ? "its state's page list" : head_->state ? "state" : head_->town ? "town" : "anchor",
                      head_->anchor_bytes);
        return;
    }
    if (!head_ || piece->number != head_->number) {
        return; // (an older offer's piece)
    }
    switch (piece->what) {
        case OfferWhat::kGone:
            if (!replaying_) { // (its anchor not taken yet: an offer asked for anew)
                coop::LogLine("session: arrival: offer %u is gone before its anchor was whole: one asked for anew\n", head_->number);
                ++counts_.anew;
                Reset();
            } else if (!frames_done_) {
                coop::LogLine("session: arrival: offer %u is gone from frame %lld: the group's frame messages from here\n", head_->number,
                              static_cast<long long>(next_out_));
                frames_done_ = true;
            }
            break;
        case OfferWhat::kAnchor:
        case OfferWhat::kPages: {
            if (piece->what != pieces_of_) {
                return; // (the list's, said again: it is whole)
            }
            std::vector<unsigned char> &whole = pieces_of_ == OfferWhat::kPages ? pages_ : anchor_;
            const auto i = static_cast<std::size_t>(piece->at) / kOfferPieceBytes;
            const std::size_t want = i < piece_asked_ms_.size() ? std::min<std::size_t>(kOfferPieceBytes, whole.size() - i * kOfferPieceBytes) : 0;
            if (want == 0 || piece->bytes.size() != want || piece_asked_ms_[i] == kHave) {
                return;
            }
            std::copy(piece->bytes.begin(), piece->bytes.end(), whole.begin() + static_cast<std::ptrdiff_t>(i * kOfferPieceBytes));
            pace_.Answered(came_ms, came_ms - piece_asked_ms_[i], !piece_again_[i]);
            piece_asked_ms_[i] = kHave;
            if (--pieces_left_ == 0) {
                counts_.anchor_ms = heard_ms_ - first_ask_ms_;
            }
            break;
        }
        case OfferWhat::kFrames:
            known_through_ = std::max(known_through_, piece->logged_through);
            if (const auto asked = frames_asked_.find(piece->at); asked != frames_asked_.end()) {
                pace_.Answered(came_ms, came_ms - asked->second, frames_again_.count(piece->at) == 0);
                frames_asked_.erase(asked);
                frames_again_.erase(piece->at);
            } else if (frames_over_.erase(piece->at) == 0 && !SwitchOn(TestSwitch::kOfferFramesUnasked)) {
                ++counts_.unasked; // (an ask answered twice: the first answer is kept; or never asked: past every ask is said)
                if (piece->at >= next_out_ + kKept && !std::exchange(unasked_said_, true)) {
                    coop::LogLine("session: arrival: offer %u: frames from %lld sent and never asked for (%d held at most): not kept\n", head_->number,
                                  static_cast<long long>(piece->at), kFramesHeldMost);
                }
                break;
            }
            for (const LoggedFrame &frame : piece->frames) {
                if (frame.frame >= next_out_) {
                    frames_.emplace(frame.frame, frame);
                }
            }
            break;
        case OfferWhat::kHead:
        case OfferWhat::kNeed:
        case OfferWhat::kGivenUp:
        case OfferWhat::kCount: break;
    }
}

void Arrival::Replaying() {
    replaying_ = true;
}

std::vector<LoggedFrame> Arrival::TakeFrames(Tick below) {
    std::vector<LoggedFrame> taken;
    while (!frames_.empty() && frames_.begin()->first < next_out_) {
        frames_.erase(frames_.begin());
    }
    while (!frames_.empty() && frames_.begin()->first == next_out_ && next_out_ < below) {
        taken.push_back(std::move(frames_.begin()->second));
        frames_.erase(frames_.begin());
        ++next_out_;
    }
    return taken;
}

// ---- an arriver's word from its head on (s7-drop-hold) ----

wire::PlayerSet RestToldTo(const OfferHead &head, wire::PlayerSet asked, wire::PlayerSet own, wire::PlayerSet company) {
    const wire::PlayerSet plays_with = SwitchOn(TestSwitch::kRestToldCompany) ? wire::PlayerSet{} : company.Without(head.in_now);
    if (SwitchOn(TestSwitch::kRestToldNow)) {
        return head.in_now.Without(own);
    }
    return SwitchOn(TestSwitch::kRestToldAsked) ? asked : wire::PlayerSet::All().Without(own).Without(plays_with);
}

wire::PlayerSet RestMovedBy(const OfferHead &head, wire::PlayerSet own) {
    return (SwitchOn(TestSwitch::kRestToldSession) ? wire::PlayerSet::All() : head.in_now).Without(own);
}

ArrivalWord::ArrivalWord(transport::Endpoint &endpoint, wire::PlayerSet own, PlayerNo arriver, wire::PlayerSet leader, wire::PlayerSet company, int delay,
                         std::uint32_t refused, std::shared_ptr<LoadWord> before)
    : endpoint_(endpoint), own_(own), arriver_(arriver), leader_(leader), company_(company), delay_(delay), refused_(refused), before_(std::move(before)) {}

void ArrivalWord::Heard(const transport::Received &received) {
    std::shared_ptr<LoadWord> word;
    {
        std::lock_guard<std::mutex> hold(lock_);
        const wire::Header         &h = received.datagram.header();
        if (!word_ && h.kind == wire::Kind::kOfferPiece && h.from && leader_.Has(*h.from)) {
            wire::Reader                    reader = received.datagram.payload("offer piece");
            const std::optional<OfferPiece> piece = ReadOfferPiece(reader);
            if (piece && piece->what == OfferWhat::kHead && piece->head.arriver == arriver_ && piece->number != refused_ &&
                !piece->head.town) { // (a town's: no frame of its is anyone's to wait for)
                std::vector<LoadWord::Own> players;
                for (PlayerNo player : AllPlayers()) {
                    if (own_.Has(player)) {
                        players.push_back(LoadWord::Own{player, piece->head.pads_from, AtRest(piece->head.before[player.row()])});
                    }
                }
                word_ = std::make_shared<LoadWord>(endpoint_, own_, RestMovedBy(piece->head, own_), RestToldTo(piece->head, leader_, own_, company_), std::move(players), delay_, piece->head.pads_from + kKept - 1);
                coop::LogLine("session: arrival: offer %u's head: this copy's players at rest by its word from frame %lld, said by its "
                              "reader thread\n",
                              piece->number, static_cast<long long>(piece->head.pads_from));
            }
        }
        word = word_ ? word_ : before_;
    }
    if (word) {
        word->Heard(received);
    }
}

std::shared_ptr<LoadWord> ArrivalWord::Word() const {
    std::lock_guard<std::mutex> hold(lock_);
    return word_;
}

} // namespace coop::session
