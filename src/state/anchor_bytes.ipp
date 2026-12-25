// anchor_bytes.ipp: an anchor as a join sends it, and read back (anchor.hpp AnchorBytes, AnchorFromBytes). Part of anchor.cpp, and taken in by
// anchor-bytes-selftest.cpp, which carries the largest there may be. Jep, 2026-12-10; its own part 2026-12-23.
namespace {

constexpr std::size_t   kMostDocument = kSaveJsonMaxBytes; // the game's own bound on a save file
constexpr std::size_t   kMostText = 4096;                  // the pad block's text, at most
constexpr int           kMostMap = 0x7FFF; // a map number, into the game's map name table (mapselect.cpp MapNameNum: some hundreds)
constexpr int kMostCredit = 5; // play_time.cpp keeps the credit below six

void PutText(wire::Writer &w, const std::string &text) {
    w.put(static_cast<std::uint32_t>(text.size()));
    w.bytes(text.data(), text.size());
}
std::string TakeText(wire::Reader &r, std::size_t most, const char *name) {
    const auto           n = static_cast<std::size_t>(r.within(r.take<std::uint32_t>(name), 0, static_cast<std::int64_t>(most), name));
    const unsigned char *from = r.bytes(n, name);
    return from != nullptr ? std::string(reinterpret_cast<const char *>(from), n) : std::string();
}

constexpr int         kMostSpotMap = 255; // save_slots.cpp ValidSpawn's bound
constexpr std::size_t kSpotBytes = 1 + sizeof(std::int32_t) + 16 * sizeof(float);

void PutSpot(wire::Writer &w, const std::optional<AnchorSpot> &spot) {
    w.put(static_cast<std::uint8_t>(spot.has_value()));
    if (spot) {
        w.put(static_cast<std::int32_t>(spot->map_no));
        for (const auto *vector : {&spot->position, &spot->rotation, &spot->camera_pos, &spot->camera_ref}) {
            for (const float value : *vector) {
                w.put(value);
            }
        }
    }
}
std::optional<AnchorSpot> TakeSpot(wire::Reader &r) {
    if (r.within(r.take<std::uint8_t>("anchor spot"), 0, 1, "anchor spot") == 0) {
        return std::nullopt;
    }
    AnchorSpot spot;
    spot.map_no = r.within(r.take<std::int32_t>("anchor spot map"), 0, kMostSpotMap, "anchor spot map");
    for (auto *vector : {&spot.position, &spot.rotation, &spot.camera_pos, &spot.camera_ref}) {
        for (float &value : *vector) {
            value = r.take<float>("anchor spot at");
            r.fits(std::isfinite(value), "anchor spot at", 0);
        }
    }
    return spot;
}

} // namespace

std::vector<unsigned char> AnchorBytes(const Anchor &anchor) {
    std::vector<unsigned char> bytes(anchor.document.size() + anchor.pad.size() + anchor.arg.size() + anchor.coop.size() + 80 + kSpotBytes);
    wire::Writer               w(bytes.data(), bytes.size());
    PutText(w, anchor.document);
    w.put(anchor.rand);
    w.put(static_cast<std::int32_t>(anchor.loop));
    w.put(static_cast<std::uint16_t>(anchor.arg.size()));
    w.bytes(anchor.arg.data(), anchor.arg.size());
    w.put(static_cast<std::int32_t>(anchor.debug));
    w.put(static_cast<std::uint8_t>(anchor.count));
    w.put(static_cast<std::uint8_t>(anchor.credit));
    PutText(w, anchor.pad);
    const AnchorScene scene = anchor.scene.value_or(AnchorScene{}); // (a link's anchor always has one: MakeAnchor's)
    w.put(static_cast<std::uint8_t>(scene.skip_load_bgm != 0));
    w.put(static_cast<std::uint8_t>(scene.skip_play_bgm != 0));
    w.put(static_cast<std::int32_t>(scene.now_map_no));
    w.put(static_cast<std::int32_t>(scene.old_map_no));
    for (const int number : {anchor.maps.main, anchor.maps.sub, anchor.maps.interior, anchor.maps.old_interior}) {
        w.put(static_cast<std::int32_t>(number));
    }
    PutSpot(w, anchor.spot);
    w.put(static_cast<std::uint32_t>(anchor.coop.size()));
    w.bytes(anchor.coop.data(), anchor.coop.size());
    bytes.resize(w.ok() ? w.size() : 0);
    if (bytes.empty() || SwitchOn(TestSwitch::kAnchorRaw)) {
        return bytes;
    }
    std::vector<unsigned char> packed; // (DC1 DCO-257, DCO-673: what a join or resync sends goes packed, the state set's LZ)
    SnapshotPack(bytes, packed);
    return packed;
}

bool AnchorUnpack(const std::vector<unsigned char> &bytes, std::vector<unsigned char> &form) {
    if (SwitchOn(TestSwitch::kAnchorRaw)) {
        form = bytes;
        return true;
    }
    return SnapshotUnpack(bytes, form);
}

std::optional<Anchor> AnchorFromBytes(const std::vector<unsigned char> &bytes) {
    wire::Reader r("anchor", bytes.data(), bytes.size());
    Anchor       anchor;
    anchor.document = TakeText(r, kMostDocument, "anchor document");
    r.fits(!anchor.document.empty(), "anchor document", 0);
    anchor.rand = r.take<std::uint32_t>("anchor rand");
    r.fits((anchor.rand & ~kRandBits) == 0, "anchor rand", static_cast<long long>(anchor.rand));
    anchor.loop = r.take<std::int32_t>("anchor loop");
    const auto           arg = static_cast<std::size_t>(r.within(r.take<std::uint16_t>("anchor arg"), 1, kAnchorArgBytes, "anchor arg"));
    const unsigned char *from = r.bytes(arg, "anchor arg");
    anchor.arg.assign(from != nullptr ? from : nullptr, from != nullptr ? from + arg : nullptr);
    anchor.debug = r.take<std::int32_t>("anchor debug");
    anchor.count = r.within(r.take<std::uint8_t>("anchor count"), 0, 1, "anchor count");
    anchor.credit = r.within(r.take<std::uint8_t>("anchor credit"), 0, kMostCredit, "anchor credit");
    anchor.pad = TakeText(r, kMostText, "anchor pad");
    AnchorScene scene;
    scene.skip_load_bgm = r.within(r.take<std::uint8_t>("anchor keep song"), 0, 1, "anchor keep song");
    scene.skip_play_bgm = r.within(r.take<std::uint8_t>("anchor keep play"), 0, 1, "anchor keep play");
    scene.now_map_no = r.within(r.take<std::int32_t>("anchor now map"), -1, kMostMap, "anchor now map");
    scene.old_map_no = r.within(r.take<std::int32_t>("anchor old map"), -1, kMostMap, "anchor old map");
    anchor.scene = scene;
    for (int *number : {&anchor.maps.main, &anchor.maps.sub, &anchor.maps.interior, &anchor.maps.old_interior}) {
        *number = r.within(r.take<std::int32_t>("anchor map number"), -1, kMostMap, "anchor map number");
    }
    anchor.spot = TakeSpot(r);
    const auto coop = static_cast<std::size_t>(r.within(r.take<std::uint32_t>("anchor coop"), 0, static_cast<std::int64_t>(kMostCoop), "anchor coop"));
    const unsigned char *part = r.bytes(coop, "anchor coop");
    anchor.coop.assign(part != nullptr ? part : nullptr, part != nullptr ? part + coop : nullptr);
    if (!r.done("anchor")) {
        return std::nullopt;
    }
    return anchor;
}
