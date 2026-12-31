// lockstep_words.ipp: the frame message and the other words on the wire, the load's word and the Load (part of lockstep.cpp, included in place: no unit of its own). Jep, 2026-12-15.
// ---- the messages ----

// The first frame whose total is not the group's, as a gone word says it to the copy it names: a held copy that answered played its hold's frames as the
// group did, so it is after them (`lacks`: the hold's first).
static std::optional<Tick> ApartBy(const GoneWord &word) {
    return word.apart >= 0 ? std::optional(word.apart) : std::nullopt;
}

// The head of each word of a group's step (a frame, a rest, a leaving, a gone player, a silence hold): the stay in the group its copy says it in. Two groups
// of one session number their frames alike, so what is in the word does not say whose it is. One reader of it, before the word's own: OfOldStay.
static Tick TakeStay(wire::Reader &r) {
    return r.within(r.take<Tick>("stay"), -1, INT64_MAX / 2, "stay");
}

bool WriteFrameMessage(wire::Writer &w, const FrameMessage &message) {
    w.put(message.stay);
    w.put(message.own.bits());
    w.put(static_cast<std::uint8_t>(message.gone_on ? 1 : 0));
    w.put(message.next);
    for (Tick held : message.held) {
        w.put(held);
    }
    w.put(message.holding.bits());
    for (std::uint16_t silence : message.silence_ms) {
        w.put(silence);
    }
    WriteTripSay(w, message.trips);
    w.put(static_cast<std::uint8_t>(message.totals.size()));
    for (const FrameMessage::Total &total : message.totals) {
        w.put(total.frame);
        w.put(total.total);
    }
    w.put(static_cast<std::uint8_t>(message.players.size()));
    for (const FrameMessage::Frames &frames : message.players) {
        w.put(static_cast<std::uint8_t>(frames.player.number()));
        w.put(frames.first);
        w.put(static_cast<std::uint8_t>(frames.inputs.size()));
        for (std::size_t i = 0; i < frames.inputs.size(); ++i) {
            WriteInput(w, frames.inputs[i]);
            w.put(static_cast<std::uint8_t>(frames.commands[i].size()));
            for (const Command &command : frames.commands[i]) {
                WriteCommand(w, command);
            }
        }
    }
    return w.ok();
}

// Checked as a whole (DC1 DCO-986, 987, its TickFits): every tick in it lies by its next as its sender's do, no further than the frames a copy
// holds (HeldThrough, FillFrames, Ran), so one damaged tick refuses it all. Taken, one far ahead was that player's newest frame for good, or this copy's
// frames held there and never sent again. By each other alone: a copy on its way back is rightly any number of frames behind its group.
std::optional<FrameMessage> ReadFrameMessage(wire::Reader &r) {
    FrameMessage message;
    message.stay = TakeStay(r);
    const std::optional<wire::PlayerSet> own = wire::PlayerSet::FromBits(r.take<wire::PlayerSet::Bits>("own"));
    r.fits(own.has_value() && !own->empty(), "own", 0);
    message.own = own.value_or(wire::PlayerSet());
    message.gone_on = r.within(r.take<std::uint8_t>("gone_on"), 0, 1, "gone_on") != 0;
    message.next = r.within(r.take<Tick>("next"), 0, INT64_MAX / 2, "next");
    for (Tick &held : message.held) {
        held = r.within(r.take<Tick>("held"), message.next - 1, message.next + kKept, "held");
    }
    const std::optional<wire::PlayerSet> holding = wire::PlayerSet::FromBits(r.take<wire::PlayerSet::Bits>("holding"));
    r.fits(holding.has_value(), "holding", 0);
    message.holding = holding.value_or(wire::PlayerSet());
    for (std::uint16_t &silence : message.silence_ms) {
        silence = r.within(r.take<std::uint16_t>("silence ms"), 0, static_cast<int>(kHoldAfterMs), "silence ms");
    }
    message.trips = ReadTripSay(r, kMaxDelay);
    const int totals = r.within(r.take<std::uint8_t>("totals"), 0, kTotalsSent, "totals");
    for (int i = 0; i < totals && r.ok(); ++i) {
        const Tick          frame = r.within(r.take<Tick>("total frame"), std::max<Tick>(0, message.next - kKept), message.next - 1, "total frame");
        const std::uint64_t total = r.take<std::uint64_t>("total");
        message.totals.push_back({frame, total});
    }
    const int players = r.within(r.take<std::uint8_t>("players"), 0, kMaxPlayers, "players");
    for (int p = 0; p < players && r.ok(); ++p) {
        const std::optional<PlayerNo> player = PlayerNo::FromNumber(r.take<std::uint8_t>("player"));
        r.fits(player.has_value() && message.own.Has(*player), "player", 0); // a copy says only its own players' inputs
        if (!player) {
            break; // (refused above: the message is refused whole)
        }
        FrameMessage::Frames frames{*player};
        frames.first = r.within(r.take<Tick>("first"), 0, INT64_MAX / 2, "first");
        const int count = r.within(r.take<std::uint8_t>("frames"), 0, kWindow, "frames");
        r.fits(count == 0 || (frames.first >= message.next - kKept && frames.first + count - 1 <= message.next + kKept), "frames far from its next", frames.first);
        for (int i = 0; i < count && r.ok(); ++i) {
            frames.inputs.push_back(ReadInput(r));
            const int n = r.within(r.take<std::uint8_t>("commands"), 0, kFrameCommandsMost, "commands");
            std::vector<Command> commands;
            for (int c = 0; c < n && r.ok(); ++c) {
                if (std::optional<Command> command = ReadCommand(r)) {
                    commands.push_back(*command);
                }
            }
            frames.commands.push_back(std::move(commands));
        }
        message.players.push_back(std::move(frames));
    }
    if (!r.done("frame message")) {
        return std::nullopt;
    }
    return message;
}

void WritePartsAsk(wire::Writer &w, const PartsAsk &ask) {
    w.put(ask.first);
    w.put(ask.last);
}

std::optional<PartsAsk> ReadPartsAsk(wire::Reader &r) {
    PartsAsk ask;
    ask.first = r.within(r.take<Tick>("first"), 0, INT64_MAX / 2, "first");
    ask.last = r.within(r.take<Tick>("last"), 0, INT64_MAX / 2, "last");
    r.fits(ask.last >= ask.first && ask.last - ask.first < kAskFrames, "last", static_cast<long long>(ask.last - ask.first));
    if (!r.done("parts ask")) {
        return std::nullopt;
    }
    return ask;
}

void WritePartsSay(wire::Writer &w, const PartsSay &say) {
    w.put(say.frame);
    w.put(static_cast<std::uint8_t>(say.parts.size()));
    for (std::uint64_t part : say.parts) {
        w.put(part);
    }
}

std::optional<PartsSay> ReadPartsSay(wire::Reader &r, std::size_t count) {
    PartsSay say;
    say.frame = r.within(r.take<Tick>("frame"), 0, INT64_MAX / 2, "frame");
    const int n = r.take<std::uint8_t>("parts");
    r.fits(static_cast<std::size_t>(n) == count, "parts", n); // another build's parts: the Hello's to refuse
    for (int i = 0; i < n && r.ok(); ++i) {
        say.parts.push_back(r.take<std::uint64_t>("part"));
    }
    if (!r.done("parts say")) {
        return std::nullopt;
    }
    return say;
}

void WriteRestWord(wire::Writer &w, const RestWord &word) {
    w.put(word.stay);
    w.put(word.own.bits());
    w.put(static_cast<std::uint8_t>(word.players.size()));
    for (const RestWord::Rest &rest : word.players) {
        w.put(static_cast<std::uint8_t>(rest.player.number()));
        w.put(rest.from);
        w.put(rest.through);
        WriteInput(w, rest.input);
    }
}

std::optional<RestWord> ReadRestWord(wire::Reader &r) {
    RestWord                             word;
    word.stay = TakeStay(r);
    const std::optional<wire::PlayerSet> own = wire::PlayerSet::FromBits(r.take<wire::PlayerSet::Bits>("own"));
    r.fits(own.has_value() && !own->empty(), "own", 0);
    word.own = own.value_or(wire::PlayerSet());
    const int players = r.within(r.take<std::uint8_t>("players"), 1, kMaxPlayers, "players");
    for (int p = 0; p < players && r.ok(); ++p) {
        const std::optional<PlayerNo> player = PlayerNo::FromNumber(r.take<std::uint8_t>("player"));
        r.fits(player.has_value() && word.own.Has(*player), "player", 0); // a copy says only its own players' rest
        if (!player) {
            break; // (refused above: the word is refused whole)
        }
        RestWord::Rest rest{*player};
        rest.from = r.within(r.take<Tick>("from"), 0, INT64_MAX / 2, "from");
        rest.through = r.within(r.take<Tick>("through"), rest.from, rest.from + kKept, "through");
        rest.input = ReadInput(r);
        r.fits(rest.input == AtRest(rest.input), "a rest with a button or a stick off rest", static_cast<long long>(rest.input.buttons));
        word.players.push_back(rest);
    }
    if (!r.done("rest word")) {
        return std::nullopt;
    }
    return word;
}

void WriteLeaveWord(wire::Writer &w, const LeaveWord &word) {
    w.put(word.stay);
    w.put(word.own.bits());
    w.put(word.last);
    w.put(static_cast<std::uint8_t>(word.why));
    w.put(word.lacks);
}

std::optional<LeaveWord> ReadLeaveWord(wire::Reader &r) {
    LeaveWord                            word;
    word.stay = TakeStay(r);
    const std::optional<wire::PlayerSet> own = wire::PlayerSet::FromBits(r.take<wire::PlayerSet::Bits>("own"));
    r.fits(own.has_value() && !own->empty(), "own", 0);
    word.own = own.value_or(wire::PlayerSet());
    word.last = r.within(r.take<Tick>("last"), 0, INT64_MAX / 2, "last");
    word.why = static_cast<LeaveWhy>(r.within(r.take<std::uint8_t>("why"), 0, static_cast<int>(LeaveWhy::kCount) - 1, "why"));
    const bool went = word.why == LeaveWhy::kWentOn;
    word.lacks = r.within(r.take<Tick>("lacks"), went ? 0 : -1, went ? word.last : -1, "lacks");
    if (!r.done("leave word")) {
        return std::nullopt;
    }
    return word;
}

const char *LeaveWhyName(LeaveWhy why) {
    switch (why) {
        case LeaveWhy::kLeft: return "left";
        case LeaveWhy::kEnded: return "ended";
        case LeaveWhy::kFirstEnding: return "first ending";
        case LeaveWhy::kLastEnding: return "last ending";
        case LeaveWhy::kGaveUp: return "gave up";
        case LeaveWhy::kWentOn: return "went on";
        case LeaveWhy::kCount: break;
    }
    return "?";
}

OutWhy OutOfLeave(LeaveWhy why) {
    switch (why) {
        case LeaveWhy::kEnded: return OutWhy::kEnded;
        case LeaveWhy::kGaveUp: return OutWhy::kGaveUp;
        case LeaveWhy::kWentOn: return OutWhy::kParted;
        case LeaveWhy::kLeft:
        case LeaveWhy::kFirstEnding: // (its bag kept, its hero free: as a quit)
        case LeaveWhy::kLastEnding:
        case LeaveWhy::kCount: break;
    }
    return OutWhy::kLeft;
}

// A word's frames: each one's input and its commands (the gone word's, the silence word's), as many as their count said.
void WriteFrames(wire::Writer &w, const std::vector<FrameInput> &inputs, const std::vector<std::vector<Command>> &commands) {
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        WriteInput(w, inputs[i]);
        w.put(static_cast<std::uint8_t>(commands[i].size()));
        for (const Command &command : commands[i]) {
            WriteCommand(w, command);
        }
    }
}

void ReadFrames(wire::Reader &r, int count, std::vector<FrameInput> &inputs, std::vector<std::vector<Command>> &commands) {
    for (int i = 0; i < count && r.ok(); ++i) {
        inputs.push_back(ReadInput(r));
        const int n = r.within(r.take<std::uint8_t>("commands"), 0, kFrameCommandsMost, "commands");
        std::vector<Command> list;
        for (int c = 0; c < n && r.ok(); ++c) {
            if (std::optional<Command> command = ReadCommand(r)) {
                list.push_back(*command);
            }
        }
        commands.push_back(std::move(list));
    }
}

void WriteGoneWord(wire::Writer &w, const GoneWord &word) {
    w.put(word.stay);
    w.put(static_cast<std::uint8_t>(word.player.number()));
    w.put(word.out);
    w.put(word.first);
    w.put(word.lacks);
    w.put(static_cast<std::uint8_t>(word.stale ? 2 : word.parted ? 1 : 0));
    w.put(word.apart);
    w.put(static_cast<std::uint8_t>(word.inputs.size()));
    WriteFrames(w, word.inputs, word.commands);
}

std::optional<GoneWord> ReadGoneWord(wire::Reader &r) {
    const Tick                    stay = TakeStay(r);
    const std::optional<PlayerNo> player = PlayerNo::FromNumber(r.take<std::uint8_t>("player"));
    if (!r.fits(player.has_value(), "player", 0) || !player) {
        return std::nullopt;
    }
    GoneWord word{*player};
    word.stay = stay;
    word.out = r.within(r.take<Tick>("out"), 0, INT64_MAX / 2, "out");
    word.first = r.within(r.take<Tick>("first"), word.out - kKept + 1, word.out, "first"); // (its frames end at or before its out)
    word.lacks = r.within(r.take<Tick>("lacks"), -1, word.out + 1, "lacks");
    const int how = r.within(r.take<std::uint8_t>("parted"), 0, 2, "parted");
    word.parted = how == 1;
    word.stale = how == 2;
    word.apart = r.within(r.take<Tick>("apart"), -1, word.out + 1, "apart");
    const int count = r.within(r.take<std::uint8_t>("frames"), 0, kWindow, "frames"); // (none: no frame of it kept, the out and lacks alone)
    r.fits(word.first + count - 1 <= word.out, "frames past its out", count);
    ReadFrames(r, count, word.inputs, word.commands);
    if (!r.done("gone word")) {
        return std::nullopt;
    }
    return word;
}

constexpr std::uint8_t kSilenceReleased = 1;
constexpr std::uint8_t kSilenceAnswer = 2;
constexpr std::uint8_t kSilenceFrames = 4; // (frames after the rest: said only where a copy lacks some, so a game of two says none)

void WriteSilenceWord(wire::Writer &w, const SilenceWord &word) {
    w.put(word.stay);
    w.put(static_cast<std::uint8_t>(word.player.number()));
    w.put(word.from);
    w.put(word.through);
    w.put(static_cast<std::uint8_t>((word.released ? kSilenceReleased : 0) | (word.answer ? kSilenceAnswer : 0) | (word.inputs.empty() ? 0 : kSilenceFrames)));
    WriteInput(w, word.rest);
    if (!word.inputs.empty()) {
        w.put(word.first);
        w.put(static_cast<std::uint8_t>(word.inputs.size()));
        WriteFrames(w, word.inputs, word.commands);
    }
}

std::optional<SilenceWord> ReadSilenceWord(wire::Reader &r) {
    const Tick                    stay = TakeStay(r);
    const std::optional<PlayerNo> player = PlayerNo::FromNumber(r.take<std::uint8_t>("player"));
    if (!r.fits(player.has_value(), "player", 0) || !player) {
        return std::nullopt;
    }
    SilenceWord word{*player};
    word.stay = stay;
    word.from = r.within(r.take<Tick>("from"), 0, INT64_MAX / 2, "from");
    word.through = r.within(r.take<Tick>("through"), word.from - 1, word.from + kKept, "through");
    const int flags = r.within(r.take<std::uint8_t>("flags"), 0, kSilenceReleased | kSilenceAnswer | kSilenceFrames, "flags");
    word.released = (flags & kSilenceReleased) != 0;
    word.answer = (flags & kSilenceAnswer) != 0;
    word.rest = ReadInput(r);
    r.fits(word.rest == AtRest(word.rest), "a rest with a button or a stick off rest", static_cast<long long>(word.rest.buttons));
    if ((flags & kSilenceFrames) != 0) {
        word.first = r.within(r.take<Tick>("first"), std::max<Tick>(0, word.from - kKept), word.from - 1, "first");
        const int count = r.within(r.take<std::uint8_t>("frames"), 1, kWindow, "frames");
        r.fits(!word.answer && word.first + count <= word.from, "frames past its hold", count);
        ReadFrames(r, count, word.inputs, word.commands);
    }
    if (!r.done("silence word")) {
        return std::nullopt;
    }
    return word;
}

// What a silence seen on one copy may be shorter by than the same one seen on the other: the link's longest gap with room (DC1
// SilenceAllowMs; 350 at most: kHoldAfterMs less kHaveStaleMs).
long long SilenceAllow(const transport::LinkStatus &status) {
    return std::clamp(std::max(status.gap_most, status.gap_most_before) + 30, 50LL, kHoldAfterMs - kHaveStaleMs);
}

long long SilenceTime(const transport::LinkStatus &status, double round_trip_ms, long long now) {
    if (status.first_heard_ms < 0 || now - status.first_heard_ms < kSilenceLearnMs || round_trip_ms < 0.0) {
        return kHoldAfterMs; // (a link's first seconds: its gaps, or its round trip, not learned yet)
    }
    const long long gap = std::max(status.gap_most, status.gap_most_before);
    const long long trip = static_cast<long long>(round_trip_ms) + kStaleFloorMs + SilenceAllow(status);
    return std::clamp(std::max(kSilenceTimes * gap, trip), kSilenceFloorMs, kHoldAfterMs);
}

// ---- a load's word, said by the reader thread ----

LoadWord::LoadWord(transport::Endpoint &endpoint, wire::PlayerSet own, wire::PlayerSet group, wire::PlayerSet hearers, std::vector<Own> players, int delay, Tick cap, std::optional<int> trip, Tick stay)
    : endpoint_(endpoint), own_(own), group_(group), hearers_(hearers), players_(std::move(players)), delay_(delay), cap_(cap), stay_(stay), first_trip_(trip) {
    std::ranges::fill(trip_, -1);
    Tick through = -1;
    for (const Own &one : players_) {
        through = through < 0 ? one.from - 1 : std::min(through, one.from - 1);
    }
    through_.store(through);
}

void LoadWord::Heard(const transport::Received &received) {
    const wire::Header &h = received.datagram.header();
    if (h.kind != wire::Kind::kFrame || !h.from || !group_.Has(*h.from) || players_.empty()) {
        return;
    }
    if (const long long after = after_ms_.load(); after > 0 && through_.load() < players_.front().from && endpoint_.StoodMs() < after) {
        return; // (a game that goes on: its frames are read by its own thread alone)
    }
    if (endpoint_.StoodMs() < stood_ms_.load()) {
        return; // (with the group, this frame no longer than another: its player's own input is under way)
    }
    wire::Reader                      reader = received.datagram.payload("frame message (a load's word)");
    const std::optional<FrameMessage> message = ReadFrameMessage(reader);
    if (!message) {
        return; // (refused and said by the reader; the game thread's Pump refuses it again, counted)
    }
    Measure(*h.from, *message);
    Say(message->next + Reach(), message->next);
}

// Which word that copy had as it sent: the one that said through the very frame it holds these players' input to. The group has gone
// on by `next` less that word's next since that one was asked for.
void LoadWord::Measure(PlayerNo from, const FrameMessage &message) {
    Tick held = message.held[players_.front().player.row()];
    for (const Own &one : players_) {
        held = std::min(held, message.held[one.player.row()]);
    }
    const std::lock_guard<std::mutex> hold(lock_);
    const auto word = std::ranges::find(said_, held, &std::pair<Tick, Tick>::first);
    if (word != said_.end()) { // (else its players' own frames, from before or after the words)
        trip_[from.row()] = static_cast<int>(std::clamp<Tick>(message.next - word->second, 0, kMaxDelay));
    }
}

int LoadWord::Reach() const {
    int said = first_trip_.value_or(-1);
    for (const std::atomic<int> &trip : trip_) {
        said = std::max(said, trip.load());
    }
    return std::max(delay_, (said >= 0 ? said : kTripUnsaid) + 1);
}

void LoadWord::Begin() {
    if (const int late = Reach() - delay_; late > 0) {
        Say(through_.load() + late, through_.load() - delay_);
    }
}

void LoadWord::Say(Tick through, Tick next) {
    Tick claimed = -1;
    {
        const std::lock_guard<std::mutex> hold(lock_);
        if (over_ || (!spoke_ && after_ms_.load() > 0 && (endpoint_.StoodMs() < after_ms_.load() || through <= through_.load()))) {
            return; // (the game went on before this word was needed, or nobody needs it yet)
        }
        spoke_ = true;
        if (through > cap_) {
            through = cap_;
            capped_.store(true);
        }
        if (through > through_.load()) {
            said_.emplace_back(through, next);
            if (said_.size() > static_cast<std::size_t>(kKept)) {
                said_.pop_front();
            }
        }
        through = std::max(through_.load(), through);
        through_.store(through);
        claimed = claimed_;
    }
    RestWord word;
    word.own = own_;
    word.stay = stay_;
    for (const Own &one : players_) { // (the frames to its last claimed one are its own messages' to say)
        if (const Tick from = std::max(one.from, claimed + 1); through >= from) {
            word.players.push_back(RestWord::Rest{one.player, from, through, one.input});
        }
    }
    if (word.players.empty()) {
        return;
    }
    unsigned char buffer[wire::kMaxPayload];
    wire::Writer  w(buffer);
    WriteRestWord(w, word);
    if (!w.ok()) {
        return;
    }
    for (PlayerNo sender : AllPlayers()) {     // sent as this copy's first player, as the lockstep sends (OwnFirst)
        if (own_.Has(sender)) {
            endpoint_.SendToPlayers(wire::Kind::kRest, sender, hearers_, w.data(), w.size());
            ++words_;
            return;
        }
    }
}

Tick LoadWord::Claim(Tick frame) {
    const std::lock_guard<std::mutex> hold(lock_);
    const Tick                        through = through_.load();
    if (through < frame) {
        claimed_ = std::max(claimed_, frame);
    }
    return through;
}

void LoadWord::SpeaksAfter(long long ms) {
    after_ms_.store(ms);
}

bool LoadWord::Woke() {
    const std::lock_guard<std::mutex> hold(lock_);
    over_ = !spoke_;
    return spoke_;
}

// This copy's decisions (a silent member's out) ride its own `frame` at the earliest, given later than planned: the gone player at rest to it, the
// word again. One whose copy catches up is here and plays to its out: its frames to there are its own (lockstep_verdict.ipp).
void Lockstep::OutsRide(Tick frame) {
    for (const Command &command : decided_) {
        const std::optional<OutCommand> out = AsOut(command);
        Departure &gone = departed_[out->player.row()];
        if (out->why == OutWhy::kCatchUp || frame <= gone.out) {
            continue;
        }
        gone.out = frame;
        RestGone(out->player);
        SendGone(out->player);
    }
}

// The last of the player's frames another copy here took that this one has not: where this copy's rest word went ahead of it (a load, a stop), a third
// played on with them. They are what the group stepped: lent by that copy (Send), never made rest or held here. One silent itself, or whose
// game stands (its beats say so, and Send is its game thread's), lends nothing: this copy goes on without them.
Tick Lockstep::LentThrough(PlayerNo player) const {
    Tick lent = -1;
    for (PlayerNo copy : AllPlayers()) {
        if (ctl_.CopyOf(player).Has(copy) || !Elsewhere().Only(InNow()).Has(copy) || !heard_from_[copy.row()] || departed_[copy.row()].out >= 0 ||
            Quiet(copy, NowMs()).value_or(kHoldAfterMs) >= kHoldAfterMs) {
            continue;
        }
        if (const long long game = ctl_.StatusTo(copy)->last_game_ms; game >= 0 && NowMs() - game >= kHoldAfterMs) {
            continue;
        }
        lent = std::max(lent, std::min(acked_[copy.row()][player.row()], heard_next_[copy.row()] - 1));
    }
    return lent;
}

// A player this copy named gone, at rest through its out in every frame nobody gave: not one here already, nor one a copy lends.
void Lockstep::RestGone(PlayerNo player) {
    const Tick lent = LentThrough(player), out = departed_[player.row()].out;
    FrameInput rest = AtRest(last_[player.row()]);
    for (Tick frame = next_; frame <= out && frame < next_ + kKept; ++frame) {
        if (const Slot *held = Held(frame, player)) {
            rest = AtRest(held->input);
        } else if (frame > lent) {
            SlotOf(frame, player) = Slot{frame, true, rest, {}};
        }
    }
}

void Lockstep::RestThrough(PlayerNo player, Tick through, const FrameInput &input) {
    if (!settings_.own.Has(player)) {
        return;
    }
    led_ = LeaderWord{}; // (a load's word, or its hold's end: no gap of the leader's word)
    SilenceHold &hold = silence_[player.row()];
    for (Tick frame = own_last_[player.row()] + 1; frame <= through && frame < next_ + kKept; ++frame) {
        Slot &slot = SlotOf(frame, player);
        slot.has = true;
        // (held: the group plays it as the leader's hold has it, though the word that names this frame is still to come; DC1 HeldPlayed, netplay_hold.cpp:2367.
        // By a load's or an arrival's word its angle was another, and one such frame set the two worlds apart)
        slot.input = hold.from >= 0 && !hold.released && frame >= hold.from ? hold.rest : input;
        slot.commands.clear();
        own_last_[player.row()] = frame;
    }
    if (hold.from >= 0 && own_last_[player.row()] + 1 >= hold.from) { // (a silence hold's frames after them: given, at rest by its word)
        own_last_[player.row()] = std::max(own_last_[player.row()], std::min(hold.through, next_ + kKept - 1));
        if (hold.released && own_last_[player.row()] >= hold.through) {
            hold = SilenceHold{};
        }
    }
    // (the frames its word gave carry no decision of this copy's: made as it woke, before it knew how far its word went, the gone player had no frame
    // from there on, and the replay stood for it at every hold: minutes. s12-stops-play-on)
    if (!decided_.empty() && player == OwnFirst()) {
        OutsRide(own_last_[player.row()] + 1);
    }
}

// ---- a load, on the game thread ----

// A word for this copy's own players, at rest from each one's next frame not given, through what this copy can hold.
static std::shared_ptr<LoadWord> WordOf(transport::Endpoint &endpoint, Lockstep &lockstep, Tick held) {
    const LockstepSettings     &settings = lockstep.settings();
    std::vector<LoadWord::Own> players;
    for (PlayerNo player : AllPlayers()) {
        if (settings.own.Has(player)) {
            players.push_back({player, lockstep.OwnLast(player) + 1, AtRest(lockstep.OwnLastInput(player))});
        }
    }
    // (the group's frames this copy can hold to replay: past them the word stops, and the group waits, said by its lockstep)
    const Tick cap = lockstep.Next() + std::clamp<Tick>(held, lockstep.delay() + 3, kKept) - 2 - lockstep.delay();
    return std::make_shared<LoadWord>(endpoint, settings.own, settings.session.Without(settings.own), settings.session.Without(settings.own), std::move(players), lockstep.delay(), cap, lockstep.TripFrames(), lockstep.Stay());
}

static void Answers(transport::Endpoint &endpoint, const std::shared_ptr<LoadWord> &word) {
    endpoint.SetAnswer(transport::Endpoint::Duty::kRest, [word](const transport::Received &received) { word->Heard(received); });
}

std::shared_ptr<LoadWord> StandWord(transport::Endpoint &endpoint, Lockstep &lockstep) {
    std::shared_ptr<LoadWord> word = WordOf(endpoint, lockstep, kKept);
    word->SpeaksAfter(kStandPlaysMs);
    Answers(endpoint, word);
    return word;
}

Load::Load(transport::Endpoint &endpoint, Lockstep &lockstep, Tick held) : Load(endpoint, lockstep, WordOf(endpoint, lockstep, held)) {
    Answers(endpoint, word_);
    if (!Alone()) { // (a player apart, or alone: nobody waits for its frames, and its presses count at once)
        word_->Begin();
    }
}

Load::Load(transport::Endpoint &endpoint, Lockstep &lockstep, std::shared_ptr<LoadWord> word)
    : endpoint_(endpoint), lockstep_(lockstep), word_(std::move(word)), answering_(true) {
    for (const LoadWord::Own &one : word_->players()) {
        from_ = from_ < 0 ? one.from : std::min(from_, one.from);
    }
}

Load::~Load() {
    if (answering_) {
        endpoint_.SetAnswer(transport::Endpoint::Duty::kRest, nullptr);
    }
}

void Load::Keep() {
    for (PlayerNo copy : AllPlayers()) {
        if (const int trip = word_->Trip(copy); trip >= 0) {
            lockstep_.TripMeasured(copy, trip);
        }
    }
    const Tick through = word_->Claim(lockstep_.Next() + lockstep_.delay()); // (the frame Input gives next)
    for (const LoadWord::Own &one : word_->players()) {
        lockstep_.RestThrough(one.player, through, one.input);
    }
}

void Load::Stop() {
    if (!answering_) {
        return;
    }
    endpoint_.SetAnswer(transport::Endpoint::Duty::kRest, nullptr); // (returns after any call running: no word after it)
    answering_ = false;
    const Tick through = word_->Through();
    for (const LoadWord::Own &one : word_->players()) {
        lockstep_.RestThrough(one.player, through, one.input);
    }
}

bool Load::Alone() const {
    return lockstep_.members().Now().in.Without(lockstep_.settings().own).empty();
}

bool Load::Behind() const {
    return answering_ && (lockstep_.Lead() > 0 || lockstep_.LateStill());
}

bool Load::End() {
    if (!answering_) {
        return true;
    }
    const bool behind = Behind();
    word_->OnlyStood(behind ? 0 : static_cast<long long>(1.5 * lockstep_.FrameMs()));
    if (behind || (pictures_-- > 0 && !Alone())) { // (nor for its first pictures: what comes after a load, an ask for a friend's world, begins at once)
        return false;
    }
    endpoint_.SetAnswer(transport::Endpoint::Duty::kRest, nullptr); // (returns after any call running: no word after it)
    answering_ = false;
    // At rest through the word's last frame. No frame after it is nobody's: the copy gives its own input for Next() + delay before
    // every frame it takes, its replay's too (Keep, then Input), so its own frames reach Next() + delay - 1 whatever the word
    // stopped at (its cap, or a frame message the game thread read before the reader thread answered it); a gap would be said by
    // Input. (The selftest's load past what a copy holds plays on with and without a rest to that frame here: s7-loads' review.)
    const Tick through = word_->Through();
    for (const LoadWord::Own &one : word_->players()) {
        lockstep_.RestThrough(one.player, through, one.input);
    }
    return true;
}
