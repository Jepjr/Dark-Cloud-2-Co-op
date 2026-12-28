// lobby_third.ipp: a third player's ask, spoken by a row's copy (lobby_row.cpp includes it in its unnamed namespace). Jep.
void ThirdFrame(long long frame) {
    LobbyRow &r = g_lobby_row;
    if (r.third_at < 0 || frame < r.third_at) {
        return;
    }
    if (!r.third_ask && !r.third_endpoint) {
        const std::optional<coop::transport::Address> host = coop::transport::Address::Parse(coop::lobby::Join().host.c_str(), coop::transport::kFirstPort);
        if (!host) {
            return; // (no host joined yet)
        }
        std::string why;
        r.third_host = *host;
        r.third_ask = coop::link::HelloAsk::Open(*host, coop::transport::PortsOfCopy(0), true, 0x7417du, &why);
        if (!r.third_ask) {
            std::fprintf(r.log, "row: lobby third frame=%lld cannot ask: %s\n", frame, why.c_str());
            std::fflush(r.log);
            r.third_at = -1;
            return;
        }
    }
    if (r.third_ask) {
        const std::optional<coop::session::Verdict> verdict = r.third_ask->Frame(coop::lobby::OwnHello());
        if (!verdict) {
            return;
        }
        std::fprintf(r.log, "row: lobby third frame=%lld hello same=%d\n", frame, verdict->same() ? 1 : 0);
        std::fflush(r.log);
        r.third_endpoint = verdict->same() ? r.third_ask->TakeEndpoint() : nullptr;
        r.third_ask.reset();
        if (!r.third_endpoint) {
            r.third_at = -1;
            return;
        }
    }
    if (r.third_frames++ % 20 == 0) { // the joiner's say again every kSayEvery frames (lobby_talk.cpp): an unnamed seat, choosing
        unsigned char       buffer[coop::wire::kMaxPayload];
        coop::wire::Writer  w(buffer);
        const std::optional<coop::session::Hello> own = coop::lobby::OwnHello();
        coop::session::WriteLobbySay(w, coop::session::LobbySay{.fit = own ? coop::session::HelloFit(*own) : 0});
        if (const std::optional<coop::wire::Datagram> d =
                w.ok() ? coop::wire::Datagram::Build(coop::wire::Kind::kLobbySay, std::nullopt, coop::wire::PlayerSet(), w.data(), w.size()) : std::nullopt) {
            r.third_endpoint->SendToAddress(r.third_host, *d);
        }
    }
    while (std::optional<coop::transport::Received> received = r.third_endpoint->Receive()) {
        if (received->datagram.header().kind != coop::wire::Kind::kLobbyRoom || !(received->from == r.third_host)) {
            continue;
        }
        coop::wire::Reader                           reader = received->datagram.payload("lobby room");
        const std::optional<coop::session::LobbyRoom> room = coop::session::ReadLobbyRoom(reader);
        if (!room) {
            continue;
        }
        const std::optional<std::string> words = coop::lobby::NoSeatWords(*room);
        SayChanged(r.third_said, "third", frame, "seat=" + std::to_string(room->yours) + " words=" + (words ? Slashed(*words) : std::string("-")));
        if (words) { // no seat: the ask is answered, as a joiner's room ends (lobby RoomHeard)
            r.third_endpoint.reset();
            r.third_at = -1;
            return;
        }
    }
}
