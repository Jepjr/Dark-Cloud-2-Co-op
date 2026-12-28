// steam_door.cpp: a copy's way in through its Steam friends (steam_door.hpp). Jep, 2026-12-26.
#include "coop/transport/steam_door.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"

namespace coop::transport {
namespace {

template <typename T> bool Done(const std::future<T> &work) {
    return work.valid() && work.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

} // namespace

SteamDoor::~SteamDoor() {
    if (starting_.valid()) {
        helper_ = starting_.get();
    }
    helper_.reset(); // (ends it; ending_'s own end is waited for by its future)
}

// Whether Steam is set up and running here, every kLookEveryMs while anything asks. A test's copy with no helper of its own has none.
void SteamDoor::Look(long long now_ms) {
    if (looked_ && now_ms < look_ms_) {
        return;
    }
    looked_ = true;
    look_ms_ = now_ms + kLookEveryMs;
    SteamCheck check;
    if (MayUseSteam(options_.helper)) {
        check = LookAtSteam(options_.helper);
    }
    now_.set_up = check.helper && check.lib;
    now_.running = options_.running.value_or(check.running);
}

void SteamDoor::End() {
    if (!helper_) {
        return;
    }
    listening_ = listing_ = false;
    told_pick_ = 0;
    told_code_.clear();
    ending_ = std::async(std::launch::async, [helper = std::move(helper_)]() mutable { helper.reset(); });
    helper_.reset();
}

// The helper started or ended to agree with `wanted`, one at a time, never waited for.
void SteamDoor::Run(bool wanted) {
    if (Done(starting_)) {
        helper_ = starting_.get();
        failed_ = !helper_;
    }
    if (Done(ending_)) {
        ending_.get();
    }
    if (helper_ && !helper_->running()) { // (it ended by itself: its reason is in the log)
        failed_ = true;
        End();
    }
    if (helper_ && !wanted) {
        End();
    }
    if (wanted && !failed_ && !helper_ && !starting_.valid() && !ending_.valid()) {
        starting_ = std::async(std::launch::async, [options = options_.helper] {
            std::string why;
            return std::shared_ptr<SteamHelper>(SteamHelper::Start(options, &why));
        });
    }
}

void SteamDoor::Host(const SteamWants &wants, bool on) {
    if (helper_ && on != listening_) {
        listening_ = on;
        helper_->Listen(on, options_.tag);
    }
    if (helper_ && on && !wants.code.empty() && wants.code != told_code_) {
        told_code_ = wants.code;
        if (!SwitchOn(TestSwitch::kSteamCodesUnsent)) { // (twin: a lobby with no code, and no code sent to a host)
            helper_->LobbySet("nat", wants.code);
        }
    }
    if (!wants.invites) {
        now_.invites = SteamInvites::kOff;
    } else if (!wants.seat_free) {
        now_.invites = SteamInvites::kFull;
    } else if (!now_.set_up) {
        now_.invites = SteamInvites::kSetup;
    } else if (!now_.running) {
        now_.invites = SteamInvites::kOpenSteam;
    } else if (!on) {
        now_.invites = SteamInvites::kOff; // (no screen open, or the helper would not run)
    } else if (!helper_ || !helper_->answered()) {
        now_.invites = SteamInvites::kOpening;
    } else {
        const wire::pipe::State state = helper_->state();
        now_.invites = !state.up ? SteamInvites::kWaiting : state.listen == 2 ? SteamInvites::kOn : SteamInvites::kOpening;
    }
}

void SteamDoor::Refuse(const std::string &why) {
    now_.stage = SteamPick::kRefused;
    now_.refused = why;
    now_.code.clear();
}

void SteamDoor::Drop() {
    left_ = now_.pick != 0 ? now_.pick : left_; // (left already, the next picked before the helper let go: still no invite)
    now_.pick = 0;
    now_.stage = SteamPick::kNone;
    now_.name.clear();
    now_.code.clear();
    now_.refused.clear();
}

void SteamDoor::Pick(const SteamWants &wants, long long now_ms) {
    if (wants.pick != asked_) { // (the asker's change alone: an invite followed is the door's, until the asker takes it over)
        asked_ = wants.pick;
        if (asked_ != now_.pick) {
            Drop();
            now_.pick = asked_;
            pick_ms_ = now_ms;
        }
    }
    const wire::pipe::State state = helper_ ? helper_->state() : wire::pipe::State{};
    if (state.join_lobby != left_) {
        left_ = 0;
    }
    if (state.join != 0 && state.join_lobby != 0 && state.join_lobby != now_.pick && state.join_lobby != left_ && told_pick_ == now_.pick && wants.list) {
        Drop(); // an invite accepted in Steam: the helper is on its way there already
        now_.pick = told_pick_ = state.join_lobby;
        pick_ms_ = now_ms;
        coop::LogLine("steam: an invite taken: joining %s's game\n", state.join_name.c_str());
    }
    if (helper_ && told_pick_ != now_.pick) {
        told_pick_ = now_.pick;
        helper_->Pick(now_.pick, options_.tag);
    }
    if (now_.pick == 0 || now_.stage == SteamPick::kRefused) {
        return;
    }
    const bool there = state.join_lobby == now_.pick;
    if (there) {
        now_.name = state.join_name;
    }
    if (there && state.join == 3 && now_.stage != SteamPick::kCode) { // (with the code here the lobby has done its part)
        Refuse(state.refused);
        return;
    }
    if (there && state.join == 2) {
        if (now_.stage != SteamPick::kCode && !state.join_code.empty()) {
            coop::LogLine("steam: the host's code came with its lobby: joining by it\n"); // (the code is its address: not written)
        }
        if (!state.join_code.empty()) {
            now_.stage = SteamPick::kCode;
            now_.code = state.join_code;
        }
        if (!wants.own_code.empty() && state.join_host != 0 && now_ms >= send_ms_ && !SwitchOn(TestSwitch::kSteamCodesUnsent)) {
            send_ms_ = now_ms + kCodeEveryMs;
            helper_->SendCode(state.join_host, wants.own_code);
        }
    }
    if (now_.stage == SteamPick::kCode) {
        return;
    }
    now_.stage = SteamPick::kJoining;
    if (failed_) {
        Refuse("Steam couldn't start.");
    } else if (now_ms - pick_ms_ >= kNoCodeMs) {
        Refuse("The host's game gave no code:\ntype the code shown on their screen.");
    }
}

const SteamDoorNow &SteamDoor::Frame(const SteamWants &wants, long long now_ms) {
    const bool hosting = wants.invites && wants.screen && wants.seat_free;
    const bool joining = wants.list || wants.pick != 0 || now_.pick != 0;
    if (!hosting && !joining) {
        failed_ = false; // (the next asking tries again: DC1 SteamGate)
    }
    if (wants.look || hosting || joining || wants.invites) {
        Look(now_ms);
    }
    Run((hosting || joining) && now_.set_up && now_.running);
    Host(wants, hosting && !failed_);
    now_.failed = failed_;
    if (helper_ && wants.list != listing_) {
        listing_ = wants.list;
        helper_->ListFriends(listing_, options_.tag);
    }
    now_.listed = false;
    now_.friends.clear();
    if (helper_ && wants.list) {
        const wire::pipe::Friends friends = helper_->friends();
        now_.listed = friends.stands == 1;
        for (const wire::pipe::FriendHost &h : now_.listed ? friends.hosts : std::vector<wire::pipe::FriendHost>{}) {
            now_.friends.push_back({h.lobby, h.name, (h.flags & wire::pipe::kInvited) != 0, (h.flags & wire::pipe::kBuildDiffers) != 0});
        }
    }
    Pick(wants, now_ms);
    return now_;
}

std::vector<std::string> SteamDoor::TakeCodes() {
    return helper_ ? helper_->TakeCodes() : std::vector<std::string>{};
}

} // namespace coop::transport
