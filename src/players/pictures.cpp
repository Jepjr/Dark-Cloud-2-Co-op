// pictures.cpp: a player's shot and its changes of the album as every copy's step runs them (s9-photos-together; photo.cpp has the
// draw's side and the store). Jep, 2026-12-19.
// Kept here from the frame's input (sync-items PutOwnPicture; unlinked from the pad read) until the step runs them, in the player's
// pass, by the game's own routines. A unit of its own: it needs the player table and the game's album, nothing of the passes.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"

namespace coop {
namespace {

// SHARED, lifetime: session. Each player's shot for its store and its changes of the album, handed to the step (unlinked at its read; over
// a link on one frame on every copy) that no step has run yet. In no sum, as the kept asks (asks.cpp g_kept; DC1 DCO-336: a command waits
// outside the state until applied): what each does is summed where it lands, the album. sum: none.
struct KeptPictures {
    static constexpr int kMost = 64;
    static constexpr int kMostIn = 2; // (one comes in some hundred frames, and a step runs it at once)
    struct Row {
        PlayerShotWord shot;
        int            count = 0;
        int            in_count = 0;
        PictureAsk     asks[kMost];
        PlayerShot     in[kMostIn]; // those of the kind kIn, in their order
    };
    Row row[kMaxPlayers];
};
KeptPictures g_kept_pictures;

// SHARED, lifetime: tick (one call long). The step's run of the game's sort: by what, and the game's key with what it had.
struct SortRun {
    bool         on = false;
    int          by = 0;
    signed char *key = nullptr;
    signed char  kept = 0;
};
SortRun g_sort_run;

CInventUserData *Album() {
    CUserDataManager *user = GetSaveData() != nullptr ? GetUserDataMan() : nullptr;
    return user != nullptr ? &user->invent_data : nullptr;
}

} // namespace

void ResetKeptPictures(PlayerNo player) {
    KeptPictures::Row &kept = g_kept_pictures.row[player.row()];
    kept.shot = {};
    kept.count = kept.in_count = 0;
}

PlayerShotWord &KeptShot(PlayerNo player) {
    return g_kept_pictures.row[player.row()].shot;
}

void HandPictures(PlayerNo player, PlayerPictures &own) {
    std::size_t handed = 0;
    while (handed < own.asks.size() && KeepPicture(player, own.asks[handed].ask, own.asks[handed].picture.empty() ? nullptr : own.asks[handed].picture.data())) {
        ++handed;
    }
    own.asks.erase(own.asks.begin(), own.asks.begin() + static_cast<std::ptrdiff_t>(handed));
}

bool KeepPicture(PlayerNo player, const PictureAsk &ask, const PlayerShot *picture) {
    KeptPictures::Row &kept = g_kept_pictures.row[player.row()];
    const bool         in = ask.kind == PictureAskKind::kIn;
    if (kept.count == KeptPictures::kMost || (in && (picture == nullptr || kept.in_count == KeptPictures::kMostIn))) {
        return false;
    }
    if (in) {
        kept.in[kept.in_count++] = *picture;
    }
    kept.asks[kept.count++] = ask;
    return true;
}

bool PicturesAsked(PlayerNo player) {
    const KeptPictures::Row &kept = g_kept_pictures.row[player.row()];
    return kept.count > 0 || kept.shot.made;
}

void EachKeptPicture(PlayerNo player, void (*each)(const PlayerShot &picture, void *with), void *with) {
    const KeptPictures::Row &kept = g_kept_pictures.row[player.row()];
    for (int i = 0; i < kept.in_count; ++i) {
        each(kept.in[i], with);
    }
}

std::uint64_t PictureWhole(const USER_PICTURE_INFO &picture) { // (0: an empty place's alone)
    if (picture.used == 0 || picture.image == nullptr) {
        return 0;
    }
    const std::int16_t shows[8] = {picture.map_no, picture.npc_no, picture.monster_no, picture.neta_id, picture.unk_8}; // (not is_new: each group's to see)
    std::uint64_t      h = 0xCBF29CE484222325ull;
    const auto         mix = [&h](const void *at) {
        std::uint64_t some = 0;
        std::memcpy(&some, at, sizeof some);
        h = (h ^ some) * 0x100000001B3ull;
        h ^= h >> 32;
    };
    mix(shows);
    mix(shows + 4);
    for (int at = 0; at < PlayerShot::kPixelBytes; at += 8) {
        mix(picture.image + at);
    }
    return h | 1;
}

int PicturePlace(int no, std::uint64_t whole) {
    CInventUserData *album = Album();
    if (album == nullptr || whole == 0) {
        return -1;
    }
    constexpr int kPlaces = static_cast<int>(std::extent_v<decltype(CInventUserData::photo)>);
    const auto    is = [&](int place) {
        USER_PICTURE_INFO picture = album->photo[place];
        picture.image = reinterpret_cast<char *>(album->photo_work[place]);
        return PictureWhole(picture) == whole;
    };
    if (no >= 0 && no < kPlaces && is(no)) {
        return no;
    }
    for (int place = 0; place < kPlaces; ++place) {
        if (is(place)) {
            return place;
        }
    }
    return -1;
}

bool AlbumHasRoom() {
    const CInventUserData *album = Album();
    return album != nullptr && std::ranges::any_of(album->photo, [](const USER_PICTURE_INFO &one) { return one.used == 0; });
}

bool PictureSortKey(signed char &key) {
    if (!g_sort_run.on) {
        return false;
    }
    g_sort_run.key = &key;
    g_sort_run.kept = key;
    key = static_cast<signed char>(g_sort_run.by);
    return true;
}

void BindAlbum() {
    if (CInventUserData *album = Album()) {
        album->ResetAddress();
    }
}

// The menu's lines for its sort (inventmn.cpp INVENT_KEY_COMMAND_SORT_PHOTOS), by the key the player's menu had: the game keeps it in a
// static of its own, each copy's menu's, which its seam hands in (PictureSortKey).
static void SortAlbum(CInventUserData &album, int by) {
    album.ResetAddress(); // (a loaded save's have none, and the sort moves the pixels by them)
    g_sort_run = SortRun{true, by, nullptr, 0};
    PictureSeiton(album.GetPhotoInfo(0), album.GetPhototWorkAdr(), static_cast<int>(std::extent_v<decltype(CInventUserData::photo)>));
    if (g_sort_run.key != nullptr) {
        *g_sort_run.key = g_sort_run.kept;
    }
    g_sort_run = SortRun{};
}

void RunPictures(PlayerNo player) {
    KeptPictures::Row &kept = g_kept_pictures.row[player.row()];
    CInventUserData   *album = Album();
    if (TakePhotoMode != TAKE_PHOTO_STORE) { // (its camera was put down meanwhile: the shot is no later store's)
        kept.shot = {};
    }
    if (album == nullptr) {
        return;
    }
    int waits = 0, in = 0, in_waits = 0;
    for (int i = 0; i < kept.count; ++i) {
        const PictureAsk ask = kept.asks[i];
        if (ask.kind == PictureAskKind::kIn) {
            const int          at = in++;
            USER_PICTURE_INFO *place = album->IsPhotoSpace(nullptr);
            if (place == nullptr) { // (another's took the last place on this tick: it waits for one)
                if (in_waits != at) {
                    kept.in[in_waits] = kept.in[at];
                }
                ++in_waits;
                kept.asks[waits++] = ask;
                continue;
            }
            USER_PICTURE_INFO from{};
            std::memcpy(static_cast<void *>(&from), kept.in[at].record.data(), sizeof from);
            Copy_USER_PICTURE_INFO(&from, place);
            dc2::memory::CopyTrackedBytes(place->image, kept.in[at].pixels.data(), PlayerShot::kPixelBytes);
            place->used = 1;
        } else if (ask.kind == PictureAskKind::kOut) {
            album->DeletePhotoData(PicturePlace(ask.no, ask.whole)); // (-1: not there any more, nothing: the game's own check)
        } else if (ask.no >= 0 && ask.no < INVENT_PHOTO_SORT_NUM) {
            SortAlbum(*album, ask.no);
        }
        SessionRow(player).user.acts_run += ask.act ? 1 : 0;
    }
    kept.count = waits;
    kept.in_count = in_waits;
}

} // namespace coop
