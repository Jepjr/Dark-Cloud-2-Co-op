// lockstep_goodbye.ipp: a copy that goes on without its group (a way taken alone, a return) waits for nobody (part of lockstep.cpp, included in
// place: no unit of its own). Jep, 2026-12-28. s9-goodbye-no-wait; DC1 DCO-951 (the Leave said first, nobody waited for), DCO-894 (said again until answered).

// The last frames of a copy gone on, the ones its outs ride among them: its group stands for them, and its game thread says nothing in the load that
// follows. So its reader thread has them: each frame message of a copy that still lacks some is answered with them, until it says that it holds them. Only
// in the stay they are of (FrameMessage::stay): the copy may come to this one's new group, whose frames have the same numbers, and would take these outs there.
struct Goodbye {
    transport::Endpoint                    &endpoint;
    PlayerNo                                sender; // (as the lockstep sends: OwnFirst)
    wire::PlayerSet                         own;
    Tick                                    last[kMaxPlayers] = {}; // each own player's last frame
    std::vector<std::vector<unsigned char>> said;                   // the frame messages, as they go
    wire::PlayerSet                         copy_of[kMaxPlayers];   // each player's copy's players
    Tick                                    stay[kMaxPlayers] = {}; // ... and its stay in the group (Lockstep::Stay)
    wire::PlayerSet                         lacks;                  // the group's players whose copy is not done (the reader thread's, once it is set)

    void Heard(const transport::Received &received) {
        const wire::Header &h = received.datagram.header();
        if (!h.from || !lacks.Has(*h.from) || h.kind != wire::Kind::kFrame) {
            return;
        }
        const wire::PlayerSet             copy = copy_of[h.from->row()];
        wire::Reader                      reader = received.datagram.payload("frame message (a goodbye)");
        const std::optional<FrameMessage> message = ReadFrameMessage(reader);
        if (!message) {
            return; // (refused and said by the reader)
        }
        bool holds = true;
        for (PlayerNo player : AllPlayers()) {
            holds = holds && (!own.Has(player) || message->held[player.row()] >= last[player.row()]);
        }
        if (holds || message->gone_on || message->stay != stay[h.from->row()]) { // (gone on: a goodbye itself)
            lacks = lacks.Without(copy);
            return;
        }
        for (const std::vector<unsigned char> &one : said) {
            endpoint.SendToPlayers(wire::Kind::kFrame, sender, copy, one.data(), one.size());
        }
    }
};

bool Lockstep::GoOn() {
    const wire::PlayerSet group = Elsewhere().Only(InNow());
    const Tick            stay = Stay();
    if (!Leave(LeaveWhy::kWentOn)) {
        return false;
    }
    if (group.empty()) {
        return true; // (nobody stands for its frames; one that went before may still be told: its word stays)
    }
    auto goodbye = std::make_shared<Goodbye>(Goodbye{.endpoint = endpoint_, .sender = *OwnFirst(), .own = settings_.own, .lacks = group});
    FrameMessage message;
    message.own = settings_.own;
    message.stay = stay;
    message.gone_on = true; // (it lacks nothing. Answered, two copies that both went on answered each other for good)
    message.next = next_;
    int own_count = 0;
    for (PlayerNo player : AllPlayers()) {
        message.held[player.row()] = HeldThrough(player);
        goodbye->last[player.row()] = own_last_[player.row()];
        goodbye->copy_of[player.row()] = ctl_.CopyOf(player);
        goodbye->stay[player.row()] = members_.Now().pads_from[player.row()];
        own_count += settings_.own.Has(player) && own_last_[player.row()] >= 0 ? 1 : 0;
    }
    for (Tick frame = std::max<Tick>(0, ran_last_ - kTotalsSent + 1); frame <= ran_last_; ++frame) {
        if (const std::optional<std::uint64_t> total = TotalOf(frame)) {
            message.totals.push_back({frame, *total});
        }
    }
    message.trips = delay_.Say(false, NowMs());
    message.trips.echo_hold = EachPlayer(kNoEcho); // (said again later as it is: no round trip is read of it)
    const std::size_t share = FrameShare(own_count, message.totals.size());
    Tick              on = -1;
    for (bool newest = false; !newest;) { // (as many messages as the frames take that somebody may lack)
        newest = FillFrames(message, group, share, on);
        Tick end = std::numeric_limits<Tick>::max();
        for (const FrameMessage::Frames &frames : message.players) {
            end = std::min(end, frames.first + static_cast<Tick>(frames.inputs.size()));
        }
        unsigned char buffer[wire::kMaxPayload];
        wire::Writer  w(buffer);
        if (end <= on || !WriteFrameMessage(w, message)) {
            break; // (none kept any more, or a bug of the room's sum: Send says it)
        }
        on = end;
        goodbye->said.emplace_back(w.data(), w.data() + w.size());
    }
    endpoint_.SetAnswer(transport::Endpoint::Duty::kGoodbye, [goodbye](const transport::Received &received) { goodbye->Heard(received); });
    return true;
}
