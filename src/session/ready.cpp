// ready.cpp: the ready table (ready.hpp; DC1's coop_ready.cpp). Jep, 2026-12-16.
#include "coop/session/ready.hpp"

#include <string>
#include <type_traits>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"

namespace coop::session {

static_assert(std::is_trivially_copyable_v<ReadyTable>, "its owner's static travels with the state as plain bytes");

namespace {

const char *KindName(ReadyKind kind) {
    switch (kind) {
        case ReadyKind::kNone: return "nothing";
        case ReadyKind::kStoryStart: return "story start";
        case ReadyKind::kItemScene: return "item scene";
        case ReadyKind::kStoryArrival: return "story arrival";
        case ReadyKind::kCount: break;
    }
    return "?";
}

std::string Names(wire::PlayerSet players) {
    std::string text;
    for (PlayerNo player : AllPlayers()) {
        if (players.Has(player)) {
            text += (text.empty() ? "player " : ", player ") + std::to_string(player.number());
        }
    }
    return text.empty() ? "nobody" : text;
}

std::string Rows(const ReadyTable &table) {
    std::string text;
    for (PlayerNo player : AllPlayers()) {
        if (table.Asked().Has(player)) {
            text += (text.empty() ? "player " : ", player ") + std::to_string(player.number()) + " " + ReadyStatusName(table.StatusOf(player));
        }
    }
    return text;
}

} // namespace

const char *ReadyStatusName(ReadyStatus status) {
    switch (status) {
        case ReadyStatus::kNotAsked: return "not asked";
        case ReadyStatus::kPending: return "not answered yet";
        case ReadyStatus::kAccepted: return "accepted";
        case ReadyStatus::kDeclined: return "declined";
        case ReadyStatus::kCount: break;
    }
    return "?";
}

bool ReadyTable::Open(ReadyKind kind, PlayerNo starter, wire::PlayerSet here) {
    if (IsOpen() || kind == ReadyKind::kNone || kind >= ReadyKind::kCount || here.Without(wire::PlayerSet::Of(starter)).empty()) {
        return false;
    }
    *this = ReadyTable{};
    kind_ = kind;
    starter_ = starter;
    for (PlayerNo player : AllPlayers()) {
        if (player != starter && here.Has(player)) {
            status_[player.row()] = ReadyStatus::kPending;
        }
    }
    LogLine("ready: player %d starts a %s: every other player asked at once; rows: %s\n", starter.number(), KindName(kind), Rows(*this).c_str());
    return true;
}

void ReadyTable::Buttons(bool cancel, bool start_now) {
    if (!IsOpen() || (cancel_ == cancel && start_now_ == start_now)) {
        return;
    }
    cancel_ = cancel;
    start_now_ = start_now;
    hand_ = ReadyButton::kStartNow; // (DC1's: not offered, it stands there as the row that says who is waited for, and takes nothing)
    ++changes_;
    LogLine("ready: the box offers %s%s\n", start_now ? "START NOW" : "no START NOW", cancel ? " and CANCEL" : ", no CANCEL");
}

wire::PlayerSet ReadyTable::Asked() const {
    wire::PlayerSet asked;
    for (PlayerNo player : AllPlayers()) {
        if (StatusOf(player) != ReadyStatus::kNotAsked) {
            asked = asked.With(wire::PlayerSet::Of(player));
        }
    }
    return asked;
}

wire::PlayerSet ReadyTable::Accepted() const {
    wire::PlayerSet accepted;
    for (PlayerNo player : AllPlayers()) {
        if (StatusOf(player) == ReadyStatus::kAccepted) {
            accepted = accepted.With(wire::PlayerSet::Of(player));
        }
    }
    return accepted;
}

bool ReadyTable::Asking(PlayerNo player) const {
    return StatusOf(player) == ReadyStatus::kPending && !waits_[player.row()];
}

bool ReadyTable::Waits(PlayerNo player) const {
    return StatusOf(player) == ReadyStatus::kPending && waits_[player.row()];
}

void ReadyTable::QuestionWaits(PlayerNo player, const char *why) {
    if (!Asking(player)) {
        return;
    }
    waits_[player.row()] = true;
    LogLine("ready: player %d is busy (%s): the question waits until the player is free\n", player.number(), why);
}

void ReadyTable::QuestionComesUp(PlayerNo player) {
    if (!Waits(player)) {
        return;
    }
    waits_[player.row()] = false;
    LogLine("ready: player %d is free: the question comes up\n", player.number());
}

void ReadyTable::SetStatus(PlayerNo player, ReadyStatus status, const char *how) {
    waits_[player.row()] = false;
    status_[player.row()] = status;
    ++changes_;
    LogLine("ready: player %d: %s (%s); rows: %s\n", player.number(), ReadyStatusName(status), how, Rows(*this).c_str());
}

void ReadyTable::Answer(PlayerNo player, bool yes) {
    if (Asking(player)) {
        SetStatus(player, yes ? ReadyStatus::kAccepted : ReadyStatus::kDeclined, yes ? "said yes" : "said no");
    }
}

void ReadyTable::Left(PlayerNo player) {
    if (starter_ == player) {
        starter_left_ = true;
    } else if (const ReadyStatus status = StatusOf(player); status == ReadyStatus::kPending || status == ReadyStatus::kAccepted) {
        SetStatus(player, ReadyStatus::kDeclined, "left");
    }
}

void ReadyTable::MoveHand() {
    if (IsOpen()) {
        hand_ = !cancel_ || hand_ == ReadyButton::kCancel ? ReadyButton::kStartNow : ReadyButton::kCancel;
    }
}

ReadyDecision ReadyTable::Decide(ReadyPick pick) {
    if (!IsOpen()) {
        return {};
    }
    ReadyOutcome outcome = ReadyOutcome::kWaiting;
    const char  *why = "";
    if (starter_left_) {
        outcome = ReadyOutcome::kCancel;
        why = "its starter left";
    } else if (pick == ReadyPick::kCancel && cancel_) {
        outcome = ReadyOutcome::kCancel;
        why = "CANCEL";
    } else if (pick == ReadyPick::kStartNow && start_now_) {
        outcome = ReadyOutcome::kStartNow;
        why = "START NOW";
    } else if (Accepted() == Asked() && !SwitchOn(TestSwitch::kReadyNoAutostart)) {
        outcome = ReadyOutcome::kStartAll;
        why = "everyone accepted: it starts by itself";
    } else if (pick != ReadyPick::kNone) {
        LogLine("ready: %s is not offered: the box waits\n", pick == ReadyPick::kCancel ? "CANCEL" : "START NOW");
    }
    if (outcome == ReadyOutcome::kWaiting) {
        return {};
    }
    if (outcome == ReadyOutcome::kCancel && SwitchOn(TestSwitch::kReadyCancelStarts)) { // (the twin: taken as START NOW)
        outcome = ReadyOutcome::kStartNow;
    }
    ReadyDecision decision{outcome, kind_, starter_, {}, Asked()};
    if (outcome != ReadyOutcome::kCancel) {
        const bool            all = outcome == ReadyOutcome::kStartNow && SwitchOn(TestSwitch::kReadyStartNowAll);
        const wire::PlayerSet along = all ? Asked() : Accepted();
        decision.goes = wire::PlayerSet::Of(*starter_).With(along);
        decision.stays = Asked().Without(along);
        LogLine("ready: %s: %s: starts with %s; left behind: %s\n", KindName(kind_), why, Names(decision.goes).c_str(), Names(decision.stays).c_str());
    } else {
        LogLine("ready: %s: %s: nothing starts, nobody moves\n", KindName(kind_), why);
    }
    *this = ReadyTable{};
    return decision;
}

void ReadyTable::Close(const char *why) {
    if (IsOpen()) {
        LogLine("ready: %s closes: %s\n", KindName(kind_), why);
        *this = ReadyTable{};
    }
}

void ReadyTable::Write(wire::Writer &w) const {
    w.put(static_cast<std::uint8_t>(kind_));
    w.put(static_cast<std::uint8_t>(starter_ ? starter_->number() : 0));
    w.put(static_cast<std::uint8_t>(starter_left_ ? 1 : 0));
    w.put(static_cast<std::uint8_t>(hand_));
    w.put(static_cast<std::uint8_t>((cancel_ ? 1 : 0) | (start_now_ ? 2 : 0)));
    w.put(changes_);
    for (PlayerNo player : AllPlayers()) {
        w.put(static_cast<std::uint8_t>(static_cast<unsigned>(StatusOf(player)) << 1 | (waits_[player.row()] ? 1u : 0u)));
    }
}

std::optional<ReadyTable> ReadyTable::Read(wire::Reader &r) {
    ReadyTable table;
    table.kind_ = static_cast<ReadyKind>(r.index(r.take<std::uint8_t>("ready kind"), static_cast<std::size_t>(ReadyKind::kCount), "ready kind"));
    table.starter_ = PlayerNo::FromNumber(r.within(r.take<std::uint8_t>("ready starter"), 0, kMaxPlayers, "ready starter"));
    table.starter_left_ = r.index(r.take<std::uint8_t>("ready starter left"), 2, "ready starter left") != 0;
    table.hand_ = static_cast<ReadyButton>(r.index(r.take<std::uint8_t>("ready hand"), static_cast<std::size_t>(ReadyButton::kCount), "ready hand"));
    const std::uint8_t buttons = r.index(r.take<std::uint8_t>("ready buttons"), 4, "ready buttons");
    table.cancel_ = (buttons & 1) != 0;
    table.start_now_ = (buttons & 2) != 0;
    table.changes_ = r.take<std::uint32_t>("ready changes");
    for (PlayerNo player : AllPlayers()) {
        const std::uint8_t row = r.index(r.take<std::uint8_t>("ready row"), static_cast<std::size_t>(ReadyStatus::kCount) * 2, "ready row");
        table.status_[player.row()] = static_cast<ReadyStatus>(row >> 1);
        table.waits_[player.row()] = (row & 1) != 0;
        r.fits(!table.waits_[player.row()] || table.StatusOf(player) == ReadyStatus::kPending, "ready row waits", row);
    }
    if (table.IsOpen()) {
        r.fits(table.starter_ && table.StatusOf(*table.starter_) == ReadyStatus::kNotAsked && !table.Asked().empty(), "ready rows", table.Asked().bits());
        r.fits(table.cancel_ || table.hand_ == ReadyButton::kStartNow, "ready hand with no CANCEL", buttons);
    } else {
        r.fits(table == ReadyTable{}, "ready closed", table.Asked().bits());
    }
    return r.ok() ? std::optional(table) : std::nullopt;
}

} // namespace coop::session
