// link_tick.ipp: the frame tick: a frame's ticks, the pad read into commands and the applied commands (part of link.cpp, included in place: no unit of its own). Jep, 2026-12-15.
// A frame the step ran, or an event movie's frame inside one: its ticks are the step's time (state step_time.hpp), their sound
// this copy's device's (view SoundOutPush). The twin (av-platform-clock) hands the time back to the platform from the row's ticks.
void FrameTicks(Link &l) {
    if (l.time_back) {
        return;
    }
    if (SwitchOn(TestSwitch::kAvPlatformClock)) {
        l.time_back = true;
        state::StepTimeEnd();
        SoundOutEnd();
        return;
    }
    state::StepTimeFrame(WorldFrameRate(), SoundOutPush);
}

// A frame the lockstep took after waiting `waited` ms on the link (s7-pacing, session pace.hpp): when its frames start before
// the group's inputs for them come, the copy's frame clock moves to where they came (view PaceMove: the waiter alone, later
// only). Frames that say nothing of it start the rule's count again: a catch-up taken at no clock's pace (behind), a load and
// its replay (its word), an arrival, a clock not on real time. The twin (no-rephase) says the rule's verdict and moves nothing:
// the clock stays where the start left it. A frame the rule does not move: room for a shrink to come (s7-input-delay, session
// delay.hpp RoomMove: the clock later, kRoomStepMs at most, before that copy's inputs come a frame later), moved at the next
// frame's start (FrameStart; none under the twin either). Each move is told the lockstep (Moved: its rooms measured again).
void Rephase(Link &l, long long waited) {
    l.room_due = 0;
    if (l.behind || l.loading > 0 || l.load || l.arrival || !PaceOnClock()) {
        l.phase.Reset();
        return;
    }
    if (!l.phase.Due(waited)) {
        l.room_due = SwitchOn(TestSwitch::kNoRephase) ? 0 : l.lockstep->RoomMove();
        return;
    }
    ++l.moves;
    const long long frame = l.due ? static_cast<long long>(l.due->frame) : -1;
    if (SwitchOn(TestSwitch::kNoRephase)) {
        coop::LogLine("link: frame %lld: its frames start before the group's inputs come: the clock stays (the twin no-rephase)\n", frame);
        return;
    }
    PaceMove(session::kPhaseMarginMs);
    l.lockstep->Moved();
    coop::LogLine("link: frame %lld: its frames started before the group's inputs came (waited %lld ms): the clock moved %lld ms past them\n",
                  frame, waited, session::kPhaseMarginMs);
}

// The game's frame starts (players SetFrameStartHook, while the link's frames run): the room Rephase found at the frame before's
// pads, moved here, so the move is the move alone (a move at the pads holds the frame's work before them too: two in a row
// showed a picture 33.3 ms, that work and the move after the last).
void FrameStart() {
    Link           &l = g_link;
    const long long room = std::exchange(l.room_due, 0);
    if (room <= 0 || !l.lockstep || l.behind || l.loading > 0 || l.load || l.arrival || !PaceOnClock()) {
        return;
    }
    PaceMove(room);
    l.lockstep->Moved();
    coop::LogLine("link: frame %lld: room for a shrink to come: the clock moved %lld ms at the frame's start\n",
                  static_cast<long long>(l.lockstep->Next()), room);
}

// Whether this copy plays the frame as one it was not in yet: below its own_from a frame is the group's, from its log (an arriver, or a
// copy that comes back). The copy's own player there is what the log says it did, for this copy as for every other of the group
// then: only a live frame's own player is played here. The twin replay-plays: played here whatever the frame, as before.
bool Replays(const Link &l, session::Tick frame) {
    return frame < l.lockstep->settings().own_from && !SwitchOn(TestSwitch::kReplayPlays);
}

std::uint8_t StickByte(int value) {
    return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
}

// A value the frame's reader takes (session::ReadFrameInput: finite, within the bound).
float Within(float value, float bound) {
    return std::isfinite(value) ? std::clamp(value, -bound, bound) : 0.0f;
}

// An own player's input as this copy's read made it (players' tick row: its pad, what holds it) with its trade box's word
// (its own asks), for the frame `delay` ahead.
session::FrameInput FromRow(const PlayerTickRow &row, const PlayerAsks &asks) {
    session::FrameInput input;
    const PlayerInput  &pad = row.pad;
    input.yaw = std::isfinite(pad.yaw) ? pad.yaw : 0.0f;
    input.eye_reverse = static_cast<std::int8_t>(pad.eye_reverse);
    for (int axis = 0; axis < 3; ++axis) { // (a camera far off or broken as nowhere: the wire carries finite values only)
        input.eye_pos[axis] = std::isfinite(pad.eye.pos[axis]) ? pad.eye.pos[axis] : 0.0f;
        input.eye_ref[axis] = std::isfinite(pad.eye.ref[axis]) ? pad.eye.ref[axis] : 0.0f;
    }
    if (pad.read) {
        input.buttons = static_cast<std::uint32_t>(pad.buttons);
        input.stick[0] = StickByte(pad.stick.lx);
        input.stick[1] = StickByte(pad.stick.ly);
        input.stick[2] = StickByte(pad.stick.rx);
        input.stick[3] = StickByte(pad.stick.ry);
        input.walk[0] = Within(pad.eye_view.walk_x, 1.0f);
        input.walk[1] = Within(pad.eye_view.walk_y, 1.0f);
        input.look[0] = Within(pad.eye_view.look_yaw, session::kMaxLook);
        input.look[1] = Within(pad.eye_view.look_pitch, session::kMaxLook);
        input.look_stick[0] = StickByte(pad.eye_view.look_lx);
        input.look_stick[1] = StickByte(pad.eye_view.look_ly);
        input.pose = static_cast<std::int8_t>(pad.pose >= 0 && pad.pose < session::kPoseSlots ? pad.pose : -1);
    }
    const PlayerTradeInput &trade = asks.trade.what != TradeSay::kNone ? asks.trade : row.trade; // (row: the twin asks-seat-only's read)
    input.trade = static_cast<std::uint8_t>(trade.what);
    input.trade_chr = static_cast<std::int16_t>(std::clamp(trade.chr_no, -1, 255));
    input.held = static_cast<std::uint8_t>((row.held.menu ? session::kHeldMenu : 0) | (row.held.pause ? session::kHeldPause : 0) |
                                           (row.held.asked ? session::kHeldAsked : 0));
    return input;
}

// A player in another place whose copy something here waits for: its quiet link asked, again and again; false while it is heard.
bool AskedIfThere(Link &l, Link::QuietLink &probe, std::optional<PlayerNo> with) {
    const std::optional<long long> quiet = with ? l.lockstep->QuietMs(*with) : std::nullopt;
    if (!quiet || *quiet < session::kQuietMs) {
        probe = Link::QuietLink{};
        return false;
    }
    const long long now = transport::Endpoint::NowMs();
    probe.since_ms = probe.since_ms != 0 ? probe.since_ms : now;
    if (now - probe.probed_ms >= session::kQuietMs) {
        probe.probed_ms = now;
        (void)l.ctl->ProbeTo(*with, ++probe.nonce);
    }
    return true;
}

// A player in another place whose talk is half done there by its word (PlayerAway::half), and whose copy answers nothing past the gone rule's time (its
// PC died, its cable is out): nobody names it gone, and it would hold every save here till it is back. This group's leader says so to it, once, by a
// command: Silent is each copy's own clock. Its next word of a talk holds again.
// So with the part of Palm Brinks it was last in (last_part): held here for it, whether it is only elsewhere or named gone since.
void TalkOfSilent(Link &l, PlayerNo player, std::vector<session::Command> &commands) {
    if (player != l.lockstep->members().Now().leader) {
        return;
    }
    for (PlayerNo talks : AllPlayers()) {
        const PlayerAway &away = SessionRow(talks).away;
        const bool        half = away.away && ((roster::In(talks) && away.half != 0) || away.last_part != 0);
        const wire::PlayerSet one = wire::PlayerSet::Of(talks);
        l.talk_let_go = half ? l.talk_let_go : l.talk_let_go.Without(one);
        if (!AskedIfThere(l, l.talk_quiet[talks.row()], half ? std::optional(talks) : std::nullopt) || l.talk_let_go.Has(talks) || !l.lockstep->Silent(talks) ||
            SwitchOn(TestSwitch::kSilentTalkHolds)) {
            continue;
        }
        l.talk_let_go = l.talk_let_go.With(one); // (once: it goes in some frames later)
        commands.push_back(session::Make(session::WorldCommand{player, 1, 1, 0, {}, WorldThing{ThingSay::kTalkSilent, 0, 0, static_cast<std::uint64_t>(talks.row()), {}}}));
    }
}

// Whether that copy has answered nothing for the time after which nothing waits for its answer (AskedIfThere; nullopt: nobody is asked).
bool AnswersNothing(Link &l, std::optional<PlayerNo> with, Link::QuietLink &probe) {
    return AskedIfThere(l, probe, with) && transport::Endpoint::NowMs() - probe.since_ms >= session::Ctl::kSilentWordsMs;
}

// An own player's question with a player in another place whose copy is not heard at all any more (it crashed; one that quit is named
// left: LeftElsewhere): ended by this player's own word, so on every copy of its group at one tick (DC1 coop_prompt.cpp:285
// QuestionGone). The time is the one after which nothing waits for that copy's answer (session ctl.hpp).
// Nothing else goes between two places while nothing happens, so a quiet link is asked first (transport's probe, answered by that copy's
// reader thread, in a load too).
void TradeWithSilent(Link &l, PlayerNo player) {
    const std::optional<PlayerNo> with = trade::AcrossWith(player);
    if (AnswersNothing(l, with, l.trade_quiet[player.row()]) && trade::EndByWord(player, OwnRow(player).trade, TickRow(player).held)) {
        coop::LogLine("link: player %d's question with player %d ends: its copy answers nothing for %lld ms\n", player.number(), with->number(),
                      l.lockstep->QuietMs(*with).value_or(0));
    }
}

// The leader's copy, its own player `leader`: an own event of a player held for its silence holds its chest, its monster or whom it speaks to while it waits for
// that one's answer. After the same time as a question's it is let go, by the leader's player's act (players event_slot.hpp SilentEventAct);
// said again after as long, for one that comes to wait only then.
void EventsOfSilent(Link &l, PlayerNo leader) {
    for (PlayerNo each : AllPlayers()) {
        Link::QuietLink               &probe = l.event_quiet[each.row()];
        const std::optional<PlayerAct> act = !l.start.own.Has(each) && l.lockstep->SilenceHeld(each) ? SilentEventAct(each) : std::nullopt;
        const bool silent = AnswersNothing(l, act ? std::optional<PlayerNo>(each) : std::nullopt, probe) || (act && SwitchOn(TestSwitch::kStalledEventGoes));
        if (silent && AskAct(leader, *act)) {
            coop::LogLine("link: player %d's own event is to be let go if it waits: its copy answers nothing for %lld ms\n", each.number(),
                          l.lockstep->QuietMs(each).value_or(0));
            probe.since_ms = transport::Endpoint::NowMs();
        }
    }
}

// What an own player's own parts here asked since its last frame's input (its menu's refreshes and close, its quick-loadout panel's
// slot, its trade box's word), taken once; the twin asks-seat-only: none (the read put them in this copy's tick, as before).
PlayerAsks TakeOwnAsks(PlayerNo player) {
    PlayerAsks asks;
    if (SwitchOn(TestSwitch::kAsksSeatOnly)) {
        return asks;
    }
    PlayerOwnRow &own = OwnRow(player);
    asks.refresh = std::min(own.refresh, PlayerAsks::kMaxRefreshes);
    asks.loadout = own.loadout;
    asks.trade = own.trade.said;
    asks.active = own.active;
    asks.skip = own.skip;
    asks.eye_end = own.eye_end;
    asks.acts = own.acts;
    asks.fishing = own.fishing;
    HandShown(own.shown, asks.shown);
    asks.mods = mods::TakeSaid(player);
    asks.settings = own.settings;
    own.settings = PlayerSettings{};
    own.acts = PlayerActs{};
    own.fishing = PlayerFishing{};
    own.refresh = 0;
    own.active = -1;
    own.skip = false;
    own.eye_end = false;
    own.loadout = PlayerLoadout{};
    own.trade.said = PlayerTradeInput{};
    return asks;
}

// The members whose held state the world's hold reads: every member of the group at the frame (its table, the same on every
// copy: a player out by its Leave or the silence rule is no member from the frame after its out, and the Roster's leave takes
// its body on the frame of its out, s7-leave-release); the twin hold-local: this copy's own players alone (the hold
// judged on each copy from its own state, as one copy's pause held the world before s7-world-hold); the twin hold-judges-gone:
// every player in the place, a gone one too (whose input at rest never holds it, so the world never holds again).
std::array<bool, kMaxPlayers> HoldJudged(const std::optional<session::Group> &group) {
    std::array<bool, kMaxPlayers> judged{};
    const bool local = SwitchOn(TestSwitch::kHoldLocal);
    const bool gone_too = SwitchOn(TestSwitch::kHoldJudgesGone);
    for (PlayerNo player : AllPlayers()) {
        const bool member = gone_too || (group && group->in.Has(player));
        judged[player.row()] = member && (!local || OwnRow(player).seat.has_value());
    }
    return judged;
}

// An own player's asks of the world as commands with its input (a refresh of its menu, its quick loadout's slot, its menu's
// close's hero, its pause's event skip, its close's fishing and eye view's end): every copy's
// step runs them in the player's pass at the frame (players' tick row, from the frame's applied commands: PutDue).
void AsksAsCommands(const PlayerAsks &asks, std::vector<session::Command> &commands) {
    // (its six single asks, its lists, the ready question's word, and the ins and outs a leader's frame carries beside them. Acts of one menu
    // frame go in one frame: a lift's copies last one batch, players acts.cpp OwnPlaces)
    static_assert(6 + PlayerShowns::kMost + PlayerSettings::kMost + PlayerActs::kMost + mods::SaidActs::kMost + 1 + 2 * kMaxPlayers <= session::kFrameCommandsMost,
                  "what a sender may say in one frame is over the frame message's bound: every copy would refuse it");
    // (their bytes are held where the frame is made, session frame_room.hpp; so that these never wait longer than they are said)
    static_assert(mods::SaidActs::kMost * session::CommandWire(session::kMaxCommandBytes) <= session::FrameRoom(session::kPadPorts) &&
                      PlayerActs::kMost * session::CommandWire(session::kPlainActBytes) <= session::FrameRoom(session::kPadPorts),
                  "a frame of a copy of two players holds one player's mods' acts, and a lift's acts whole");
    if (asks.refresh > 0) {
        commands.push_back(session::Make(session::RefreshCommand{std::min(asks.refresh, session::kMaxRefreshes)}));
    }
    if (asks.loadout.slot >= 0 && asks.loadout.slot < session::kLoadoutSlots) {
        session::LoadoutCommand loadout;
        loadout.slot = asks.loadout.slot;
        std::copy(asks.loadout.entry.begin(), asks.loadout.entry.end(), loadout.entry);
        commands.push_back(session::Make(loadout));
    }
    if (asks.active >= 0 && asks.active < session::kActiveHeroes) {
        commands.push_back(session::Make(session::ActiveCommand{asks.active}));
    }
    if (asks.skip) {
        commands.push_back(session::Make(session::SkipCommand{}));
    }
    if (asks.eye_end) { // (the step runs it in the player's key pass, its camera in)
        commands.push_back(session::Make(session::EyeEndCommand{}));
    }
    if (asks.fishing.pieces > 0 && asks.fishing.pieces <= session::kFishingPieces) { // (the step runs it after the acts, by its row)
        const auto item = [](int no) { return std::clamp(no, -32768, 32767); };
        commands.push_back(session::Make(session::FishingCommand{asks.fishing.pieces, asks.fishing.fishing, asks.fishing.reload,
                                                                 item(asks.fishing.rod), item(asks.fishing.bait)}));
    }
    for (int i = 0; i < asks.shown.count && i < PlayerShowns::kMost; ++i) { // its copy's words on its windows (text_windows.cpp)
        const PlayerShown &shown = asks.shown.list[static_cast<std::size_t>(i)];
        if (shown.serial >= 1 && shown.serial < session::kShownSerials && shown.state >= 0 && shown.state < session::kShownStates) {
            commands.push_back(session::Make(session::ShownCommand{shown.serial, shown.state, std::clamp(shown.page, 0, session::kShownPages - 1)}));
        }
    }
    for (int i = 0; i < asks.settings.count && i < PlayerSettings::kMost; ++i) { // its page's session settings (the leader's alone)
        const PlayerSetting &one = asks.settings.list[static_cast<std::size_t>(i)];
        if (one.setting >= 0 && one.setting < kSessionSettings) {
            const auto setting = static_cast<SessionSetting>(one.setting);
            commands.push_back(session::Make(session::SettingCommand{setting, std::clamp(one.value, 0, SessionSettingHigh(setting))}));
        }
    }
    ModActsAsCommands(asks.mods, commands); // (other mods' acts it did: mod_acts.hpp)
    for (int i = 0; i < asks.acts.count && i < PlayerActs::kMost; ++i) { // its menu's acts, one command each, in their order
        const PlayerAct  &act = asks.acts.list[static_cast<std::size_t>(i)];
        const auto        place = [](const ActPlace &p) { return session::ActPlace{static_cast<int>(p.kind), p.no, p.hero}; };
        commands.push_back(session::Make(session::ActCommand{static_cast<int>(act.kind), place(act.a), place(act.b), place(act.c), std::clamp(act.quantity, 0, 255), act.note,
                                                             std::clamp(act.seen.item, 0, session::kActItems - 1), std::clamp(act.seen.count, 0, 255), act.seen.first}));
    }
}

// An own player's acts while its frames are given for it (a hold, a load's word): its own row keeps them, until it has no room for one more
// lift. They then wait in the lockstep, in their order: past the row's list a lift was told in part, and its item was doubled or gone.
void ActsWaitLong(session::Lockstep &lockstep, PlayerNo player) {
    PlayerOwnRow &own = OwnRow(player);
    if (own.acts.count <= PlayerActs::kMost - PlayerActs::kLift) {
        return;
    }
    PlayerAsks asks;
    asks.acts = std::exchange(own.acts, PlayerActs{});
    std::vector<session::Command> commands;
    AsksAsCommands(asks, commands);
    lockstep.Later(player, commands);
}

// What an own player's box or question of the ready question said (view ready_box.cpp), as its word on every copy's frame, once.
void ReadyAsCommand(PlayerNo player, std::vector<session::Command> &commands) {
    static_assert(static_cast<int>(ReadySaid::kYes) == static_cast<int>(session::ReadySay::kYes) + 1 &&
                      static_cast<int>(ReadySaid::kCancel) == static_cast<int>(session::ReadySay::kCancel) + 1 &&
                      static_cast<int>(ReadySaid::kSwap) == static_cast<int>(session::ReadySay::kSwap) + 1,
                  "the box's words are the command's, after none");
    PlayerReadyBox &box = OwnRow(player).ready;
    if (box.said != ReadySaid::kNone && box.number > 0) {
        commands.push_back(session::Make(session::ReadyCommand{box.number, static_cast<session::ReadySay>(static_cast<int>(box.said) - 1)}));
    }
    box.said = ReadySaid::kNone;
}

void SayWayIn(Link &l, PlayerNo goer, wire::PlayerSet goes); // (link_leave.ipp)

// The frame's words on the ready question, and what they come to (sync-story): as the frame is taken, before its hold is judged, so a
// place where everyone is asked is answered though it is held.
void StoryTaken(const session::Due &due) {
    std::vector<sync::StorySay> said;
    for (const session::Outcome &outcome : due.applied ? due.applied->outcomes : std::vector<session::Outcome>{}) {
        if (const std::optional<session::ReadyCommand> word = session::AsReady(outcome.command); word && outcome.refusal == session::Refusal::kNone) {
            said.push_back(sync::StorySay{outcome.sender, *word});
        }
    }
    sync::StoryFrame(said, WorldFrameRate());
    if (const std::optional<sync::StoryGo> go = sync::TakeStoryGo()) {
        SayWayIn(g_link, go->starter, go->goes);
    }
    const bool replays = Replays(g_link, due.frame); // (old news in a frame it replays: told then)
    for (const sync::StoryTold &told : sync::TakeStoryTold()) {
        if (replays || !g_link.start.own.Has(told.to)) {
            continue;
        }
        if (told.word == sync::StoryWord::kDidNotCome) {
            ShowNotice(ShownName(told.about) + " didn't make it.");
            continue;
        }
        const bool without = told.word == sync::StoryWord::kStartedWithout;
        ShowPlayerNotice(told.about, ShownName(told.about) + (without ? " started the story scene without you" : " is waiting for you"),
                         without ? kRowStartedWithout : kRowWaitingForYou);
    }
}

// After a step: each story scene it held for a hero's player elsewhere (players story_call TakeNeeds), told in that player's row on the
// screen of who set it off, or of everyone in the place but that player (a floor's opening). Never in a step this copy replays.
void StoryNeeds(Link &l) {
    const std::vector<story_call::Need> needs = story_call::TakeNeeds();
    if (!l.lockstep || Replays(l, l.lockstep->Next() - 1)) {
        return;
    }
    for (const story_call::Need &need : needs) {
        for (PlayerNo to : AllPlayers()) {
            const bool told = need.setter ? to == *need.setter : InPlace(to) && to != need.hero;
            if (told && l.start.own.Has(to)) {
                ShowPlayerNotice(need.hero, ShownName(need.hero) + (need.waits ? " is waiting for you" : " is needed for a story scene"),
                                 need.waits ? kRowWaitingForYou : kRowNeeded);
                break; // (its row, once on this copy's screen)
            }
        }
    }
}

PlayerStick StickOf(const session::FrameInput &input) {
    return PlayerStick{input.stick[0], input.stick[1], input.stick[2], input.stick[3]};
}

// A frame into every player's tick row (each player the Roster has in: a pad read for it, the same on every copy; its buttons
// and sticks before are what the frame before gave it, never a seat's own read).
void PutDue(const session::Due &due, bool again = false) {
    FrameInputs inputs;
    inputs.again = again;
    for (PlayerNo player : AllPlayers()) {
        if (!roster::In(player)) {
            continue;
        }
        const session::Due::Player &one = due.players[player.row()];
        PlayerInput                &pad = inputs.pad[player.row()];
        inputs.given[player.row()] = true;
        inputs.replayed[player.row()] = g_link.start.own.Has(player) && Replays(g_link, due.frame);
        pad.read = true;
        pad.buttons = static_cast<int>(one.input.buttons);
        pad.previous = static_cast<int>(one.before.buttons);
        pad.stick = StickOf(one.input);
        pad.stick_before = StickOf(one.before);
        pad.yaw = one.input.yaw;
        pad.eye_reverse = static_cast<signed char>(one.input.eye_reverse);
        std::copy(std::begin(one.input.eye_pos), std::end(one.input.eye_pos), std::begin(pad.eye.pos));
        std::copy(std::begin(one.input.eye_ref), std::end(one.input.eye_ref), std::begin(pad.eye.ref));
        pad.eye_view = PlayerEyeView{one.input.walk[0], one.input.walk[1], one.input.look[0], one.input.look[1],
                                     one.input.look_stick[0], one.input.look_stick[1]};
        pad.pose = one.input.pose;
        inputs.trade[player.row()] = PlayerTradeInput{static_cast<TradeSay>(one.input.trade), one.input.trade_chr};
        inputs.held[player.row()] = PlayerHeld{(one.input.held & session::kHeldMenu) != 0, (one.input.held & session::kHeldPause) != 0,
                                                 (one.input.held & session::kHeldAsked) != 0, (one.input.held & session::kHeldAway) != 0};
    }
    // Each player's own asks the frame's commands carried, as the member table took them (in the one order; a refused one,
    // from a sender not in or not counting yet, is no ask)
    for (const session::Outcome &outcome : due.applied ? due.applied->outcomes : std::vector<session::Outcome>{}) {
        if (outcome.refusal != session::Refusal::kNone || !session::IsOwnAsk(outcome.command.kind())) {
            continue;
        }
        PlayerAsks &asks = inputs.asks[outcome.sender.row()];
        if (const std::optional<session::RefreshCommand> refresh = session::AsRefresh(outcome.command)) {
            asks.refresh = std::min(asks.refresh + refresh->times, PlayerAsks::kMaxRefreshes);
        } else if (const std::optional<session::LoadoutCommand> loadout = session::AsLoadout(outcome.command)) {
            asks.loadout.slot = loadout->slot;
            std::copy(std::begin(loadout->entry), std::end(loadout->entry), asks.loadout.entry.begin());
        } else if (const std::optional<session::ActiveCommand> active = session::AsActive(outcome.command)) {
            asks.active = active->hero;
        } else if (session::AsSkip(outcome.command)) {
            asks.skip = true;
        } else if (session::AsEyeEnd(outcome.command)) {
            asks.eye_end = true;
        } else if (const std::optional<session::FishingCommand> fishing = session::AsFishing(outcome.command)) {
            asks.fishing = PlayerFishing{fishing->pieces, fishing->fishing, fishing->reload, fishing->rod, fishing->bait};
        } else if (const std::optional<session::ShownCommand> shown = session::AsShown(outcome.command)) {
            if (asks.shown.count < PlayerShowns::kMost) { // (a sender says at most kMost a frame: AsksAsCommands)
                asks.shown.list[static_cast<std::size_t>(asks.shown.count++)] = PlayerShown{shown->serial, shown->state, shown->page};
            }
        } else if (const std::optional<session::SettingCommand> setting = session::AsSetting(outcome.command)) {
            if (asks.settings.count < PlayerSettings::kMost) { // (a sender says at most kMost a frame: AsksAsCommands)
                asks.settings.list[static_cast<std::size_t>(asks.settings.count++)] = PlayerSetting{static_cast<int>(setting->setting), setting->value};
            }
        } else if (TakeModAct(outcome.command, asks.mods)) { // (another mod's act: mod_acts.hpp)
        } else if (const std::optional<session::ActCommand> act = session::AsAct(outcome.command); act && asks.acts.count < PlayerActs::kMost) {
            const auto place = [](const session::ActPlace &p) { return ActPlace{static_cast<ActPlaceKind>(p.kind), p.no, p.hero}; };
            asks.acts.list[static_cast<std::size_t>(asks.acts.count++)] =
                PlayerAct{static_cast<ActKind>(act->kind), place(act->a), place(act->b), place(act->c), act->quantity, act->note, ActSeen{act->first, act->seen_item, act->seen_count}};
        }
    }
    PutFrameInputs(inputs);
}

void SayApplied(const session::Due &due) {
    if (!due.applied) {
        return;
    }
    for (const session::Outcome &outcome : due.applied->outcomes) {
        coop::LogLine("link: frame %lld: player %d's %s: %s\n", static_cast<long long>(due.frame), outcome.sender.number(),
                      session::CommandKindName(outcome.command.kind()), session::RefusalName(outcome.refusal));
    }
}
