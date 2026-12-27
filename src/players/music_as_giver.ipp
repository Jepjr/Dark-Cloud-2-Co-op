// music_as_giver.ipp: before a return's state is put, the giver's song loaded here at the giver's numbers (part of bodies.cpp, included in place:
// no unit of its own). Jep, 2026-12-26 (s10-music-carried). A sound bank is each copy's own and in no state, its tables lie in the scene's memory,
// which is: a song the group loaded again meanwhile (a fishing begun and ended) lies there at other numbers than this copy's bank names, and one it
// changed is not here at all. The bank is then dead: silent, its volume read as 0 at the next start. The place's own turn of numbers (arena_turns.ipp)
// covers a song loaded with the place; this one covers the rest. DC1's answer: DCO2-NEW-coop-s7-continue-music's.

namespace {

// The song of the copy that gives a state: the scene's entry in use (-1: none told), what is loaded and played there, its memory's numbers.
struct GiverMusic {
    s32               slot = -1;
    s32               load_no = -1, play_no = -1, state = 0, vol = 0;
    float             volf = 1.0f;
    state::LoadCounts begun{};
};
static_assert(std::is_trivially_copyable_v<GiverMusic>, "it goes as bytes");

GiverMusic MusicNow() {
    GiverMusic    out;
    CScene *const scene = g_place.scene;
    if (scene == nullptr || SwitchOn(TestSwitch::kReturnMusicOwn)) {
        return out;
    }
    const CScene::BGM_INFO *const info = scene->GetActiveBgmInfo();
    for (const state::LoadCounts &one : state::BegunInside(&info->stack, nullptr)) {
        if (one.arena == static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&info->stack))) {
            out = {scene->bgm_no, info->load_no, info->play_no, scene->GetBGMState(), info->vol, info->volf * info->fade_volf * info->master_volf, one};
        }
    }
    return out;
}

// (The word's last bytes: BodiesWorn.)
GiverMusic MusicOf(const std::vector<unsigned char> &bytes) {
    GiverMusic music;
    std::memcpy(static_cast<void *>(&music), bytes.data() + bytes.size() - sizeof music, sizeof music);
    return music;
}

bool WellFormed(const GiverMusic &as) {
    const std::uint64_t counts[] = {as.begun.counts.generation, as.begun.counts.lease, as.begun.counts.text};
    return as.slot == -1 || (as.slot >= 0 && as.slot < static_cast<s32>(std::size(g_place.scene->bgm)) && as.load_no >= -1 && as.load_no < 0x10000 && as.play_no >= -1 &&
                             as.play_no < 0x100 && as.vol >= -1 && as.vol <= 127 && as.volf >= 0.0f && as.volf <= 4.0f &&
                             std::all_of(std::begin(counts), std::end(counts), [](std::uint64_t count) { return count >= 1 && count <= state::kMostCount; }));
}

} // namespace

// Last of a state's loads: a fishing's start loads its own music, and the end of this copy's own the town's again. True: a song was loaded or stopped here, so the scene's music
// volume, which is summed, is the giver's before the state is in.
bool MusicAsGiver(const BodiesToLoad &bodies) {
    CScene *const scene = g_place.scene;
    if (scene == nullptr || !bodies.arenas || bodies.worn.size() < sizeof(GiverMusic)) {
        return false;
    }
    const GiverMusic as = MusicOf(bodies.worn);
    if (as.slot < 0 || !WellFormed(as)) {
        return false;
    }
    CScene::BGM_INFO &info = scene->bgm[as.slot];
    if (scene->bgm_no == as.slot && info.load_no == as.load_no && bodies.arenas->Meets(&info.stack)) {
        return false; // (the same song at the giver's numbers, or the put turns them: it plays on)
    }
    const auto        began = std::chrono::steady_clock::now();
    const s32         was = scene->GetActiveBgmInfo()->load_no, skips_load = scene->skip_load_bgm, skips_play = scene->skip_play_bgm;
    state::LoadRecord record;
    record.load = 1;
    record.arenas = {as.begun};
    bool whole = as.load_no < 0;
    scene->StopBGM(0);
    scene->bgm_no = as.slot;
    scene->skip_load_bgm = scene->skip_play_bgm = 0;
    const auto counted = state::LoadCountedFrom(record, [&] {
        scene->InitBGM(); // (its load number too: the song that is loaded is else not loaded again)
        if (as.load_no >= 0) {
            constexpr std::size_t              kReadQuadwords = 260000; // (as LoadAs's: an open menu may hold the game's)
            const std::unique_ptr<u_long128[]> read(new u_long128[kReadQuadwords]);
            whole = scene->LoadBGM(as.load_no, std::span<u8>(reinterpret_cast<u8 *>(read.get()), kReadQuadwords * sizeof(u_long128))) != 0;
        }
    });
    if (whole && as.play_no >= 0 && (as.state == 1 || as.state == 2)) { // (playing, or paused: CScene::SetActiveBgmStatus)
        scene->PlayBGM(as.play_no, as.vol, as.volf);
        if (as.state == 2) {
            scene->PauseBGM();
        }
    }
    scene->skip_load_bgm = skips_load;
    scene->skip_play_bgm = skips_play;
    Say("players: the giver's song %d loaded here (here %d), state %d: %s in %.0f ms; %zu arenas at the giver's numbers, %zu refused%s%s", as.load_no, was, as.state,
        whole ? "whole" : "CHECK not to be had", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), counted ? counted->set : 0,
        counted ? counted->refused : 0, counted && counted->refused != 0 ? ": " : "", counted ? counted->first_refused.c_str() : "");
    return true;
}
