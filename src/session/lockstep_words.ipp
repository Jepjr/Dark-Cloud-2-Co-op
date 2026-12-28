// lockstep_words.ipp: the frame message and the other words on the wire, the load's word and the Load (part of lockstep.cpp, included in place: no unit of its own). Jep, 2026-12-15.
// ---- the messages ----

// The first frame whose total is not the group's, as a gone word says it to the copy it names: a held copy that answered played its hold's frames as the
// group did, so it is after them (`lacks`: the hold's first).
static std::optional<Tick> ApartBy(const GoneWord &word) {
    return word.apart >= 0 && !SwitchOn(TestSwitch::kGoneApartUnread) ? std::optional(word.apart) : std::nullopt;
}

bool WriteFrameMessage(wire::Writer &w, const FrameMessage &message) {
    w.put(message.own.bits());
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
    const std::optional<wire::PlayerSet> own = wire::PlayerSet::FromBits(r.take<std::uint8_t>("own"));
    r.fits(own.has_value() && !own->empty(), "own", 0);
    message.own = own.value_or(wire::PlayerSet());
    message.next = r.within(r.take<Tick>("next"), 0, INT64_MAX / 2, "next");
    for (Tick &held : message.held) {
        held = r.within(r.take<Tick>("held"), message.next - 1, message.next + kKept, "held");
    }
    const std::optional<wire::PlayerSet> holding = wire::PlayerSet::FromBits(r.take<std::uint8_t>("holding"));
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
    const std::optional<wire::PlayerSet> own = wire::PlayerSet::FromBits(r.take<std::uint8_t>("own"));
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
    w.put(word.own.bits());
    w.put(word.last);
    w.put(static_cast<std::uint8_t>(word.why));
    w.put(word.lacks);
}

std::optional<LeaveWord> ReadLeaveWord(wire::Reader &r) {
    LeaveWord                            word;
    const std::optional<wire::PlayerSet> own = wire::PlayerSet::FromBits(r.take<std::uint8_t>("own"));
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
    w.put(static_cast<std::uint8_t>(word.player.number()));
    w.put(word.out);
    w.put(word.first);
    w.put(word.lacks);
    w.put(static_cast<std::uint8_t>(word.parted ? 1 : 0));
    w.put(word.counts);
    w.put(word.apart);
    w.put(static_cast<std::uint8_t>(word.inputs.size()));
    WriteFrames(w, word.inputs, word.commands);
}

std::optional<GoneWord> ReadGoneWord(wire::Reader &r) {
    const std::optional<PlayerNo> player = PlayerNo::FromNumber(r.take<std::uint8_t>("player"));
    if (!r.fits(player.has_value(), "player", 0) || !player) {
        return std::nullopt;
    }
    GoneWord word{*player};
    word.out = r.within(r.take<Tick>("out"), 0, INT64_MAX / 2, "out");
    word.first = r.within(r.take<Tick>("first"), word.out - kKept + 1, word.out, "first"); // (its frames end at or before its out)
    word.lacks = r.within(r.take<Tick>("lacks"), -1, word.out + 1, "lacks");
    word.parted = r.within(r.take<std::uint8_t>("parted"), 0, 1, "parted") != 0;
    word.counts = r.within(r.take<Tick>("counts"), -1, INT64_MAX / 2, "counts"); // (past its out where it was cut in its replay)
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
    const std::optional<PlayerNo> player = PlayerNo::FromNumber(r.take<std::uint8_t>("player"));
    if (!r.fits(player.has_value(), "player", 0) || !player) {
        return std::nullopt;
    }
    SilenceWord word{*player};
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

// The release's nearness and lead: our frames (DC1's tick counts), or DC1's times under the twin (lockstep.hpp kHoldCloseTimes).
Tick HoldClose() { return SwitchOn(TestSwitch::kHoldDc1Times) ? kHoldCloseTimes : kHoldCloseFrames; }
int  HoldLead() { return SwitchOn(TestSwitch::kHoldDc1Times) ? kHoldLeadTimes : kHoldLead; }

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
    const long long trip = SwitchOn(TestSwitch::kSilenceUnderTrip) ? 0 : static_cast<long long>(round_trip_ms) + kStaleFloorMs + SilenceAllow(status);
    return std::clamp(std::max(kSilenceTimes * gap, trip), kSilenceFloorMs, kHoldAfterMs);
}

// ---- a load's word, said by the reader thread ----

LoadWord::LoadWord(transport::Endpoint &endpoint, wire::PlayerSet own, wire::PlayerSet group, wire::PlayerSet hearers, std::vector<Own> players, int delay, Tick cap)
    : endpoint_(endpoint), own_(own), group_(group), hearers_(hearers), players_(std::move(players)), delay_(delay), cap_(cap) {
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
    wire::Reader                      reader = received.datagram.payload("frame message (a load's word)");
    const std::optional<FrameMessage> message = ReadFrameMessage(reader);
    if (!message) {
        return; // (refused and said by the reader; the game thread's Pump refuses it again, counted)
    }
    Tick through = message->next + delay_;
    if (through > cap_) {
        through = cap_;
        capped_.store(true);
    }
    Tick claimed = -1;
    {
        const std::lock_guard<std::mutex> hold(lock_);
        through = std::max(through_.load(), through);
        through_.store(through);
        claimed = claimed_;
    }
    RestWord word;
    word.own = own_;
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
    if (through < frame && !SwitchOn(TestSwitch::kRestWordUnclaimed)) {
        claimed_ = std::max(claimed_, frame);
    }
    return through;
}

// ---- a load, on the game thread ----

Load::Load(transport::Endpoint &endpoint, Lockstep &lockstep, Tick held) : endpoint_(endpoint), lockstep_(lockstep) {
    const LockstepSettings     &settings = lockstep.settings();
    std::vector<LoadWord::Own> players;
    for (PlayerNo player : AllPlayers()) {
        if (settings.own.Has(player)) {
            players.push_back({player, lockstep.OwnLast(player) + 1, AtRest(lockstep.OwnLastInput(player))});
            from_ = from_ < 0 ? players.back().from : std::min(from_, players.back().from);
        }
    }
    // (the group's frames this copy can hold to replay: past them the word stops, and the group waits, said by its lockstep)
    const Tick cap = lockstep.Next() + std::clamp<Tick>(held, lockstep.delay() + 3, kKept) - 2 - lockstep.delay();
    word_ = std::make_shared<LoadWord>(endpoint, settings.own, settings.session.Without(settings.own), settings.session.Without(settings.own), std::move(players), lockstep.delay(), cap);
    std::shared_ptr<LoadWord> word = word_;
    endpoint.SetAnswer(transport::Endpoint::Duty::kRest, [word](const transport::Received &received) { word->Heard(received); });
    answering_ = true;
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

bool Load::Behind() const {
    return answering_ && (lockstep_.Lead() > 0 || lockstep_.LateStill());
}

bool Load::End() {
    if (!answering_) {
        return true;
    }
    if (Behind()) {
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
