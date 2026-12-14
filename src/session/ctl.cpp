// ctl.cpp: the control words' one answered channel (ctl.hpp; DC1 netplay_ctl.cpp). Jep, 2026-12-15.
#include "coop/session/ctl.hpp"

#include <algorithm>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"

namespace coop::session {
namespace {

std::optional<PlayerNo> Lowest(wire::PlayerSet set) {
    for (PlayerNo player : AllPlayers()) {
        if (set.Has(player)) {
            return player;
        }
    }
    return std::nullopt;
}

} // namespace

bool WriteCtl(wire::Writer &w, const CtlMessage &message) {
    w.put(static_cast<std::uint8_t>(message.kind));
    w.put(message.epoch);
    w.put(message.seq);
    if (message.kind != wire::Kind::kCtl) {
        w.put(message.base);
        w.put(message.said_to.bits());
        w.put(static_cast<std::uint16_t>(message.bytes.size()));
        w.bytes(message.bytes.data(), message.bytes.size());
    }
    return w.ok();
}

std::optional<CtlMessage> ReadCtl(wire::Reader &r) {
    CtlMessage message;
    message.kind = static_cast<wire::Kind>(r.take<std::uint8_t>("word kind"));
    // (an offer's piece: the one that gives it up, offer.hpp kGivenUp; every other piece is the transfer's)
    r.fits(message.kind == wire::Kind::kCtl || message.kind == wire::Kind::kOfferPiece || wire::EventKind(message.kind), "word kind",
           static_cast<int>(message.kind));
    message.epoch = r.take<std::uint32_t>("outbox");
    r.fits(message.epoch != 0, "outbox", message.epoch);
    message.seq = r.take<std::uint32_t>("word number");
    if (message.kind != wire::Kind::kCtl) {
        r.fits(message.seq != 0, "word number", message.seq);
        message.base = r.take<std::uint32_t>("oldest word");
        r.fits(message.base != 0 && message.base <= message.seq, "oldest word", message.base);
        const auto                           bits = r.take<std::uint8_t>("said to");
        const std::optional<wire::PlayerSet> said_to = wire::PlayerSet::FromBits(bits);
        r.fits(said_to && !said_to->empty(), "said to", bits);
        message.said_to = said_to.value_or(wire::PlayerSet());
        const auto size = r.take<std::uint16_t>("word bytes");
        if (const unsigned char *from = r.bytes(size, "word bytes"); from != nullptr) {
            message.bytes.assign(from, from + size);
        }
    }
    if (!r.done("control word")) {
        return std::nullopt;
    }
    return message;
}

bool Ctl::Say(wire::PlayerSet to, wire::Kind kind, const wire::Writer &word) {
    if (!word.ok() || word.size() > kCtlWordMost) {
        ++counts_.refused;
        coop::LogLine("session: ctl: a word of kind %d not said: %zu bytes%s, %zu at most (a bug of its sum)\n", static_cast<int>(kind),
                      word.size(), word.ok() ? "" : " and more", kCtlWordMost);
        return false;
    }
    const long long       now = endpoint_.Now();
    const wire::PlayerSet said_to = to.Without(own_);
    for (PlayerNo player : AllPlayers()) {
        if (!said_to.Has(player)) {
            continue;
        }
        Outbox &out = out_[player.row()];
        if (out.epoch == 0) {
            out.epoch = transport::NewSession(); // (a random number, never 0)
        }
        out.words.push_back(Word{out.next++, kind, said_to, {word.data(), word.data() + word.size()}, now, now, 0});
        ++counts_.said;
        SendDue(player, now);
        if (SwitchOn(TestSwitch::kCtlUnanswered)) {
            out.words.clear(); // (the twin: sent once, never again)
        }
    }
    return true;
}

// An outbox's words to send now: each not sent yet, or not answered in time, the oldest first, kInFlight bytes of them at most
// (one word always: none is larger than that).
void Ctl::SendDue(PlayerNo to, long long now) {
    Outbox                       &out = out_[to.row()];
    const std::optional<PlayerNo> from = Lowest(own_);
    const auto                    again = std::max(kAgainMs, static_cast<long long>(trip_[to.row()] * 1.5));
    std::size_t                   flight = 0;
    for (Word &word : out.words) {
        flight += kCtlHead + word.bytes.size();
        if (!from || flight > kInFlight) {
            return;
        }
        if (word.sends > 0 && now - word.sent_ms < again) {
            continue;
        }
        unsigned char buffer[wire::kMaxPayload];
        wire::Writer  w(buffer);
        WriteCtl(w, CtlMessage{word.kind, out.epoch, word.seq, out.words.front().seq, word.said_to, word.bytes});
        endpoint_.SendToPlayers(wire::Kind::kCtl, *from, wire::PlayerSet::Of(to), w.data(), w.size());
        counts_.again += word.sends > 0 ? 1 : 0;
        ++word.sends;
        word.sent_ms = now;
    }
}

std::optional<transport::Received> Ctl::Receive() {
    while (ready_.empty()) {
        std::optional<transport::Received> received = endpoint_.Receive();
        if (!received) {
            Owed(endpoint_.Now());
            return std::nullopt;
        }
        const wire::Header &h = received->datagram.header();
        if (h.from && h.session != 0 && session_[h.from->row()] != h.session) { // (a new copy: what was said to its earlier one is not its)
            if (session_[h.from->row()] != 0) {
                Settle(*h.from);
            }
            session_[h.from->row()] = h.session;
        }
        if (h.kind == wire::Kind::kCtl) {
            Heard(*received);
        } else if (wire::EventKind(h.kind)) {
            ++counts_.refused;
            wire::Refused("an event alone", received->datagram.size(), "kind", static_cast<int>(h.kind));
        } else {
            return received;
        }
    }
    std::optional<transport::Received> word = std::move(ready_.front());
    ready_.pop_front();
    return word;
}

void Ctl::Heard(const transport::Received &received) {
    const wire::Header             &h = received.datagram.header();
    wire::Reader                    reader = received.datagram.payload("control word");
    const std::optional<CtlMessage> message = ReadCtl(reader);
    const std::optional<PlayerNo>   to = Lowest(h.to.Only(own_));
    if (!message || !h.from || !to || own_.Has(*h.from) || message->said_to.Has(*h.from)) {
        ++counts_.refused;
        return;
    }
    if (message->kind == wire::Kind::kCtl) { // an answer, to what was said to its player
        Outbox &out = out_[h.from->row()];
        while (message->epoch == out.epoch && !out.words.empty() && out.words.front().seq <= message->seq) {
            const Word &word = out.words.front();
            if (word.sends > 1) {
                coop::LogLine("session: ctl: player %d's copy answered word %u (kind %d) after %d sends, %lld ms\n", h.from->number(), word.seq,
                              static_cast<int>(word.kind), word.sends, endpoint_.Now() - word.first_ms);
            }
            out.words.pop_front();
        }
        return;
    }
    Inbox &in = in_[to->row()][h.from->row()];
    if (message->epoch != in.epoch) {
        if (message->epoch == in.before) {
            return; // (the sender's outbox before this one: let go there)
        }
        const std::uint32_t before = in.epoch;
        in = Inbox{};
        in.epoch = message->epoch;
        in.before = before;
    }
    if (message->base > in.next) { // (those before it come no more: answered under another inbox, or the twin's)
        in.next = message->base;
        in.held.erase(in.held.begin(), in.held.lower_bound(in.next));
    }
    in.due = true;
    if (message->seq < in.next || in.held.count(message->seq) != 0 || (message->seq != in.next && in.held.size() >= kHeldAhead)) {
        return; // (had already, or too far ahead of a gap: it comes again)
    }
    const std::optional<wire::Datagram> alone = received.datagram.Carried(message->kind, message->said_to, message->bytes.data(), message->bytes.size());
    if (!alone) {
        ++counts_.refused;
        return;
    }
    in.held.emplace(message->seq, transport::Received{*alone, received.link, received.from, received.at_ms});
    for (auto next = in.held.begin(); next != in.held.end() && next->first == in.next; next = in.held.erase(next), ++in.next) {
        if (Lowest(next->second.datagram.header().to.Only(own_)) == to) { // (said to two players of this copy: by the lowest alone)
            ready_.push_back(std::move(next->second));
            ++counts_.handed;
        }
    }
}

// What the channel owes once a pass has read everything that came: its answers, and the words due again.
void Ctl::Owed(long long now) {
    for (PlayerNo player : AllPlayers()) {
        for (PlayerNo sender : AllPlayers()) {
            Inbox &in = in_[player.row()][sender.row()];
            if (!in.due) {
                continue;
            }
            in.due = false;
            unsigned char buffer[kCtlHead];
            wire::Writer  w(buffer);
            WriteCtl(w, CtlMessage{wire::Kind::kCtl, in.epoch, in.next - 1, 0, {}, {}});
            endpoint_.SendToPlayers(wire::Kind::kCtl, player, wire::PlayerSet::Of(sender), w.data(), w.size());
        }
        SendDue(player, now);
    }
}

bool Ctl::Answered(wire::PlayerSet by) const {
    for (PlayerNo player : AllPlayers()) {
        if (by.Has(player) && !out_[player.row()].words.empty()) {
            return false;
        }
    }
    return true;
}

bool Ctl::AnsweredByHeard(wire::PlayerSet by) const {
    wire::PlayerSet heard;
    const long long now = endpoint_.Now();
    for (PlayerNo player : AllPlayers()) {
        const std::optional<transport::LinkStatus> link = StatusTo(player);
        const long long                            last = link ? (SwitchOn(TestSwitch::kHungAlive) ? link->last_heard_ms : link->last_game_ms) : -1; // (its game answers a word, not its reader)
        if (by.Has(player) && (SwitchOn(TestSwitch::kWordsForgotten) || (last >= 0 && now - last < kSilentWordsMs))) {
            heard = heard.With(wire::PlayerSet::Of(player)); // (the twin: every one waited for, as before)
        }
    }
    return Answered(heard);
}

void Ctl::Settle(PlayerNo player) {
    out_[player.row()] = Outbox{}; // (the next word to it begins an outbox of its own)
}

void Ctl::Plays(wire::PlayerSet own) {
    for (PlayerNo player : AllPlayers()) {
        plays_[player.row()] = own.Has(player) ? own : plays_[player.row()].Without(own);
    }
}

wire::PlayerSet Ctl::CopyOf(PlayerNo player) const {
    wire::PlayerSet copy = wire::PlayerSet::Of(player).With(plays_[player.row()]);
    if (SwitchOn(TestSwitch::kLinkForCopy) && !own_.Has(player)) { // the twin: all this copy reaches by one link, as before
        const std::optional<PeerIx> link = endpoint_.RouteOf(player);
        for (PlayerNo each : AllPlayers()) {
            copy = link && !own_.Has(each) && endpoint_.RouteOf(each) == link ? copy.With(wire::PlayerSet::Of(each)) : copy;
        }
    }
    return copy;
}

void Ctl::Clear() {
    for (Outbox &out : out_) {
        out = Outbox{};
    }
}

} // namespace coop::session
