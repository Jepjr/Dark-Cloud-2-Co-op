// photos.cpp: the album's pictures as things with an id (things.hpp; s9-photos-apart). Jep, 2026-12-19.
// A picture taken by one group stands in every group's album once, and one thrown away (or moved to the album file) is gone from all.
// DC1's answer: coop_items.cpp (an id never given twice, found by looking; gone for good). DC1 has no camera: what a picture is made of is
// DC2's (userdata.hpp USER_PICTURE_INFO and its 8 KB of photo_work), and it is larger than a command's one thing, so it is told as a head
// and its parts (world_word.hpp LargeThing), each a command of the lockstep: on every copy of a group a picture is in on one frame, and an
// arriver has it from its anchor or from the log it replays.
// The album holds 30 (the game's). What is told past that waits in the table, in its order, and goes in as a place gets free.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/beside_save.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/shots_on_the_way.hpp"
#include "coop/sync-items/table.hpp"
#include "coop/sync-items/things.hpp"

namespace coop::sync {
namespace {

struct SavedPicture {
    PictureRecord record;
    unsigned char pixels[kPicturePixels] = {};
};
static_assert(sizeof(SavedPicture) == sizeof(PictureRecord) + kPicturePixels);
// SHARED, lifetime: process (as things.cpp g_unsettled: set whole at each load of a save, emptied by a new game, read as the table begins on
// the copy that opens the session). The pictures a save kept that had no place in the album.
std::vector<SavedPicture> g_saved_pictures;

// What is on its way as a save's image is built, and goes after it (players beside_save.hpp): this copy's own files alone, nothing the step reads.
// LOCAL, lifetime: session. Each player's own pictures on their way, and the one this copy sends for its player.
struct OwnOnTheWay {
    beside::ShotsOnTheWay way;
    SavedPicture          sent;
};
OwnOnTheWay g_own_on_the_way[kMaxPlayers];
// LOCAL, lifetime: session. The images under way: whether the bytes have pictures at their end, and which of the other groups' it waits for.
struct PicturesOnTheWay {
    struct Save {
        std::uint64_t              image = 0;
        bool                       follow = false;
        std::vector<std::uint64_t> ids;
    };
    Save saves[beside::kImages];
};
PicturesOnTheWay g_pictures_on_the_way;

CInventUserData *Album() {
    CUserDataManager *user = GetSaveData() != nullptr ? GetUserDataMan() : nullptr;
    return user != nullptr ? &user->invent_data : nullptr;
}
const unsigned char *PixelsOf(const CInventUserData &album, int place) {
    return reinterpret_cast<const unsigned char *>(album.photo_work[place]);
}
PictureRecord RecordOf(const USER_PICTURE_INFO &photo) {
    return PictureRecord{static_cast<std::int16_t>(photo.is_new != 0 ? 1 : 0), photo.map_no, photo.npc_no, photo.monster_no, photo.unk_8, photo.neta_id};
}
PictureRecord RecordIn(const PlayerShotWord &shot) {
    USER_PICTURE_INFO photo{};
    std::memcpy(static_cast<void *>(&photo), shot.record.data(), sizeof photo);
    return RecordOf(photo);
}
std::uint64_t WholeOfPicture(PictureRecord record, const unsigned char *pixels) { // (never 0: an empty place's)
    record.is_new = 0;
    std::uint64_t h = Mix(kHashFrom, &record, sizeof record);
    for (std::size_t at = 0; at < kPicturePixels; at += sizeof h) { // (eight bytes at a time: the whole album is summed at each look)
        std::uint64_t some = 0;
        std::memcpy(&some, pixels + at, sizeof some);
        h = (h ^ some) * 0x100000001B3ull;
        h ^= h >> 32;
    }
    return h | 1;
}
std::uint64_t WholeAt(const CInventUserData &album, int place) {
    return album.photo[place].used != 0 ? WholeOfPicture(RecordOf(album.photo[place]), PixelsOf(album, place)) : 0;
}

int PlaceOfPicture(std::uint64_t id) {
    const auto *const at = std::ranges::find(g_things.pictures, id, &PictureEntry::id);
    return id != 0 && at != std::end(g_things.pictures) ? static_cast<int>(at - std::begin(g_things.pictures)) : -1;
}
PictureComing *ComingOf(std::uint64_t id) {
    PictureComing *const end = g_things.coming + g_things.coming_count;
    PictureComing *const at = std::find_if(g_things.coming, end, [&](const PictureComing &one) { return one.id == id; });
    return at != end ? at : nullptr;
}
void DropComing(PictureComing *at) {
    std::copy(at + 1, g_things.coming + g_things.coming_count, at);
    g_things.coming[--g_things.coming_count] = PictureComing{};
}

// A picture both groups have alike (as the table begins) is named by what it is; the nth of several alike.
std::uint64_t ContentId(std::uint64_t whole) {
    for (std::uint64_t nth = 0;; ++nth) {
        const std::uint64_t parts[] = {whole, nth};
        const std::uint64_t id = Mix(Mix(kHashFrom, "picture", 7), parts, sizeof parts) | 1;
        if (PlaceOfPicture(id) < 0 && ComingOf(id) == nullptr && GoneAt(id) < 0) {
            return id;
        }
    }
}

// A picture as a large thing: its head (its record, its pixels' sum and their size; rev: its parts) and its parts in order.
void SayLarge(ThingsSaid &say, ThingSay head_say, ThingSay part_say, std::uint8_t town, std::uint64_t id, const PictureRecord &record, std::uint64_t whole,
              const unsigned char *pixels) {
    WorldThing head{head_say, town, kPictureParts, id, {}};
    const auto size = static_cast<std::uint32_t>(kPicturePixels);
    std::memcpy(head.bytes.data(), &record, sizeof record);
    std::memcpy(head.bytes.data() + sizeof record, &whole, sizeof whole);
    std::memcpy(head.bytes.data() + sizeof record + sizeof whole, &size, sizeof size);
    say.push_back(head);
    for (std::uint16_t part = 0; part < kPictureParts; ++part) {
        const std::size_t at = part * kThingBytes;
        WorldThing        one{part_say, town, part, id, {}};
        std::memcpy(one.bytes.data(), pixels + at, std::min(kThingBytes, kPicturePixels - at));
        say.push_back(one);
    }
}
void SayPicture(ThingsSaid &say, const PictureEntry &entry, const PictureRecord &record, const unsigned char *pixels) {
    SayLarge(say, ThingSay::kPhoto, ThingSay::kPhotoPart, 0, entry.id, record, entry.whole, pixels);
}

// A head as it was said (SayLarge), or nothing where it is none: no picture larger than the parts it says, or of a record no picture has.
struct LargeHead {
    PictureRecord record;
    std::uint64_t whole = 0;
};
std::optional<LargeHead> HeadOf(const WorldThing &thing) {
    LargeHead     head;
    std::uint32_t size = 0;
    std::memcpy(&head.record, thing.bytes.data(), sizeof head.record);
    std::memcpy(&head.whole, thing.bytes.data() + sizeof head.record, sizeof head.whole);
    std::memcpy(&size, thing.bytes.data() + sizeof head.record + sizeof head.whole, sizeof size);
    const std::int16_t shows[] = {head.record.map_no, head.record.npc_no, head.record.monster_no, head.record.unk_8};
    if (thing.id == 0 || head.whole == 0 || size != kPicturePixels || thing.rev != kPictureParts || std::ranges::any_of(shows, [](std::int16_t no) { return no < -1; })) {
        coop::LogLine("sync-items: a picture told that is none (%u bytes in %u parts): refused\n", size, static_cast<unsigned>(thing.rev));
        return std::nullopt;
    }
    return head;
}

// Into the album's first free place, as the game's own store does (IsPhotoSpace); false: none is free.
bool IntoAlbum(CInventUserData &album, const PictureRecord &record, const unsigned char *pixels, int &place) {
    USER_PICTURE_INFO *photo = album.IsPhotoSpace(&place);
    if (photo == nullptr) {
        return false;
    }
    std::memcpy(album.photo_work[place], pixels, kPicturePixels);
    photo->is_new = record.is_new != 0;
    photo->map_no = record.map_no;
    photo->npc_no = record.npc_no;
    photo->monster_no = record.monster_no;
    photo->unk_8 = record.unk_8;
    photo->neta_id = record.neta_id;
    photo->used = 1;
    return true;
}

} // namespace

// What is in the album now against the table: a picture the same stays, in its place or where the menu's sort put it; one that is not there
// any more is gone for good; one that was not there is new. A picture's "new" mark is no change of it.
void LookPictures(ThingsSaid &say, bool first) {
    const CInventUserData *album = Album();
    if (album == nullptr) {
        return;
    }
    std::uint64_t now[kPictures];
    bool          same = true;
    for (int i = 0; i < kPictures; ++i) {
        now[i] = WholeAt(*album, i);
        same = same && now[i] == g_things.pictures[i].whole;
    }
    if (same) {
        return;
    }
    PictureEntry old[kPictures];
    std::copy(std::begin(g_things.pictures), std::end(g_things.pictures), old);
    std::fill(std::begin(g_things.pictures), std::end(g_things.pictures), PictureEntry{});
    for (int i = 0; i < kPictures; ++i) {
        if (now[i] != 0 && old[i].whole == now[i]) {
            g_things.pictures[i] = std::exchange(old[i], PictureEntry{});
        }
    }
    for (int i = 0; i < kPictures; ++i) {
        PictureEntry *const was = now[i] != 0 && g_things.pictures[i].id == 0 ? std::ranges::find(old, now[i], &PictureEntry::whole) : std::end(old);
        if (was != std::end(old)) {
            g_things.pictures[i] = std::exchange(*was, PictureEntry{});
        }
    }
    for (const PictureEntry &gone : old) {
        if (gone.id != 0 && GoneAt(gone.id) < 0) {
            MarkGone(gone.id, 0);
            say.push_back(WorldThing{ThingSay::kPhotoGone, 0, 0, gone.id, {}});
        }
    }
    for (int i = 0; i < kPictures; ++i) {
        PictureEntry &entry = g_things.pictures[i];
        if (now[i] == 0 || entry.id != 0) {
            continue;
        }
        if (!first) {
            g_things.chain = Mix(g_things.chain, "picture", 7) | 1;
        }
        entry = PictureEntry{first ? ContentId(now[i]) : g_things.chain, now[i]};
        SayPicture(say, entry, RecordOf(album->photo[i]), PixelsOf(*album, i));
    }
    g_things.pictures_settle = true; // (a place may be free)
}

bool PicturesMayCome() { // (a head or two may be on their way already)
    return g_things.coming_count < kPicturesWait - kMaxPlayers;
}

namespace {
void AfterSave(PicturesOnTheWay::Save &way, const PictureRecord &record, const unsigned char *pixels) {
    std::vector<unsigned char> bytes;
    if (!std::exchange(way.follow, true)) {
        bytes.insert(bytes.end(), kUnsettledBytes, kPicturesFollow);
    }
    Put(bytes, &record, 1);
    Put(bytes, pixels, kPicturePixels);
    beside::Add(way.image, bytes, false);
}

SavedPicture SavedFrom(const PlayerShot &picture) {
    SavedPicture saved;
    saved.record = RecordIn(picture);
    std::memcpy(saved.pixels, picture.pixels.data(), kPicturePixels);
    return saved;
}

// The player's own pictures that are not in the album yet, as a save's image is built. Those whose pixels this copy has go into the save now:
// the ones its step has not run, and, on the copy that sends them, the ones on their way. The rest is owed (players shots_on_the_way.hpp).
void TakeOwn(PlayerNo player, std::uint64_t image, std::vector<SavedPicture> &now) {
    EachKeptPicture(player, [](const PlayerShot &picture, void *with) { static_cast<std::vector<SavedPicture> *>(with)->push_back(SavedFrom(picture)); }, &now);
    const auto &asks = OwnRow(player).pictures.asks;
    const auto  shot = [](const PlayerPictures::One &one) { return !one.picture.empty() && !one.ask.act; };
    const auto  shots = static_cast<int>(std::ranges::count_if(asks, shot));
    const OwnComing &own = g_things.own[player.row()];
    OwnOnTheWay     &on_the_way = g_own_on_the_way[player.row()];
    auto             take = on_the_way.way.Image(image % beside::kImages, own.serial, own.done, shots);
    if (take.sent) {
        now.push_back(on_the_way.sent);
    }
    for (const PlayerPictures::One &one : asks) {
        if (!one.picture.empty() && (one.ask.act || take.unsent-- > 0)) {
            now.push_back(SavedFrom(one.picture.front()));
        }
    }
}
} // namespace

// One of another group's, on every copy of this one at one frame. Its stream's order is kept (words_had.hpp), so a part is the next one or
// of a picture that is not wanted here: gone, here already, or refused.
void PutPicture(const WorldThing &thing) {
    PictureComing *const coming = ComingOf(thing.id);
    if (thing.say == ThingSay::kPhotoGone) {
        MarkGone(thing.id, 0);
        for (PicturesOnTheWay::Save &way : g_pictures_on_the_way.saves) {
            std::erase(way.ids, thing.id);
        }
        if (coming != nullptr) {
            DropComing(coming);
        }
        g_things.pictures_settle = true;
        return;
    }
    if (thing.say == ThingSay::kPhoto) {
        const std::optional<LargeHead> head = HeadOf(thing);
        if (!head) {
            return;
        }
        if (coming != nullptr || PlaceOfPicture(thing.id) >= 0 || GoneAt(thing.id) >= 0) {
            return;
        }
        if (g_things.coming_count == kPicturesWait) { // (the leader holds them back before: PicturesMayCome)
            coop::LogLine("sync-items: a picture told past %d that wait: refused\n", kPicturesWait);
            return;
        }
        PictureComing &one = g_things.coming[g_things.coming_count++];
        one = PictureComing{};
        one.id = thing.id;
        one.whole = head->whole;
        one.record = head->record;
        return;
    }
    if (coming == nullptr || thing.rev != coming->parts || coming->parts >= kPictureParts) {
        return;
    }
    const std::size_t at = coming->parts * kThingBytes;
    std::memcpy(coming->pixels + at, thing.bytes.data(), std::min(kThingBytes, kPicturePixels - at));
    if (++coming->parts < kPictureParts) {
        return;
    }
    if (WholeOfPicture(coming->record, coming->pixels) != coming->whole) {
        coop::LogLine("sync-items: picture %016llx is not what its head says: refused\n", static_cast<unsigned long long>(coming->id));
        DropComing(coming);
        return;
    }
    for (PicturesOnTheWay::Save &way : g_pictures_on_the_way.saves) {
        if (std::erase(way.ids, coming->id) != 0) {
            AfterSave(way, coming->record, coming->pixels);
        }
    }
    g_things.pictures_settle = true;
}

// At each frame's end, on every copy alike: what is gone leaves the album, then what is all here takes the places free, in its order.
void SettlePictures(bool in_hands) {
    for (PlayerNo player : AllPlayers()) {
        if (SessionRow(player).away.away) {
            OwnOnTheWayPut(player);
        }
    }
    CInventUserData *album = Album();
    if (!g_things.begun || !g_things.pictures_settle || album == nullptr || in_hands) {
        return;
    }
    g_things.pictures_settle = false;
    for (int i = 0; i < kPictures; ++i) {
        if (g_things.pictures[i].id != 0 && GoneAt(g_things.pictures[i].id) >= 0) {
            album->DeletePhotoData(i);
            g_things.pictures[i] = PictureEntry{};
        }
    }
    int wait = 0;
    for (PictureComing *one = g_things.coming; one != g_things.coming + g_things.coming_count;) {
        int place = -1;
        if (one->parts < kPictureParts || wait > 0 || !IntoAlbum(*album, one->record, one->pixels, place)) {
            wait += one->parts < kPictureParts ? 0 : 1;
            ++one;
            continue;
        }
        g_things.pictures[place] = PictureEntry{one->id, one->whole};
        DropComing(one);
    }
    if (wait > 0) {
        coop::LogLine("sync-items: the album is full: %d pictures of players elsewhere wait for a place\n", wait);
    }
}

void ForgetOwnOnTheWay(PlayerNo player) {
    g_own_on_the_way[player.row()] = {};
}
void OwnOnTheWayPut(PlayerNo player) { // (what came meanwhile came to the state put in here)
    g_own_on_the_way[player.row()].way.Over();
}
void ForgetPicturesOnTheWay() {
    g_pictures_on_the_way = {};
}
bool PicturesOwed(std::uint64_t image) {
    const std::size_t slot = image % beside::kImages;
    return g_pictures_on_the_way.saves[slot].image == image &&
           (!g_pictures_on_the_way.saves[slot].ids.empty() || std::ranges::any_of(g_own_on_the_way, [&](const OwnOnTheWay &own) { return own.way.Owes(slot); }));
}

// As the table begins: what is in the album, and what the save kept beside it, is every group's alike.
void BeginPictures() {
    ThingsSaid none;
    LookPictures(none, true);
    for (const SavedPicture &saved : g_saved_pictures) {
        const std::uint64_t whole = WholeOfPicture(saved.record, saved.pixels), id = ContentId(whole);
        PictureComing      &one = g_things.coming[g_things.coming_count++]; // (no more than kPicturesWait: GivePictures)
        one.id = id;
        one.whole = whole;
        one.record = saved.record;
        one.parts = kPictureParts;
        std::memcpy(one.pixels, saved.pixels, kPicturePixels);
    }
    g_things.pictures_settle = true;
}

void PicturesBytes(std::vector<unsigned char> &into) {
    const std::int32_t head[] = {g_things.pictures_settle ? 1 : 0, g_things.coming_count};
    Put(into, head, std::size(head));
    Put(into, g_things.pictures, kPictures);
    for (int i = 0; i < g_things.coming_count; ++i) {
        const PictureComing &one = g_things.coming[i];
        const std::uint64_t  ids[] = {one.id, one.whole};
        Put(into, ids, std::size(ids));
        Put(into, &one.record, 1);
        Put(into, &one.parts, 1);
        Put(into, one.pixels, std::min(one.parts * kThingBytes, kPicturePixels));
    }
    for (const OwnComing &one : g_things.own) {
        const std::uint64_t ids[] = {one.serial, one.done, one.whole};
        Put(into, ids, std::size(ids));
        Put(into, &one.record, 1);
        Put(into, &one.town, 1);
        Put(into, &one.parts, 1);
        Put(into, one.pixels, std::min(one.parts * kThingBytes, kPicturePixels));
    }
}

bool TakePictures(std::span<const unsigned char> &from, Table &into) {
    std::int32_t head[2] = {};
    if (!Take(from, head, std::size(head)) || head[0] < 0 || head[0] > 1 || head[1] < 0 || head[1] > kPicturesWait || !Take(from, into.pictures, kPictures)) {
        return false;
    }
    into.pictures_settle = head[0] != 0;
    into.coming_count = head[1];
    for (int i = 0; i < into.coming_count; ++i) {
        PictureComing &one = into.coming[i];
        std::uint64_t  ids[2] = {};
        if (!Take(from, ids, std::size(ids)) || !Take(from, &one.record, 1) || !Take(from, &one.parts, 1) || one.parts > kPictureParts ||
            !Take(from, one.pixels, std::min(one.parts * kThingBytes, kPicturePixels))) {
            return false;
        }
        one.id = ids[0];
        one.whole = ids[1];
    }
    for (OwnComing &one : into.own) {
        std::uint64_t ids[3] = {};
        if (!Take(from, ids, std::size(ids)) || !Take(from, &one.record, 1) || !Take(from, &one.town, 1) || one.town > 1 || !Take(from, &one.parts, 1) ||
            one.parts > kPictureParts || !Take(from, one.pixels, std::min(one.parts * kThingBytes, kPicturePixels))) {
            return false;
        }
        one.serial = ids[0];
        one.done = ids[1];
        one.whole = ids[2];
    }
    return true;
}

namespace {
void TakeOwn(PlayerNo player, std::uint64_t image, std::vector<SavedPicture> &now);
}

void SavePictures(std::vector<unsigned char> &into, std::uint64_t image) {
    std::vector<SavedPicture> now = g_saved_pictures;
    const bool                begun = g_things.begun;
    if (begun) {
        now.clear();
        for (int i = 0; i < g_things.coming_count; ++i) {
            const PictureComing &one = g_things.coming[i];
            if (one.parts == kPictureParts) {
                SavedPicture &saved = now.emplace_back();
                saved.record = one.record;
                std::memcpy(saved.pixels, one.pixels, kPicturePixels);
            }
        }
    }
    if (begun && image != 0) {
        PicturesOnTheWay::Save &way = g_pictures_on_the_way.saves[image % beside::kImages];
        way = {};
        way.image = image;
        for (PlayerNo player : AllPlayers()) {
            TakeOwn(player, image, now);
        }
        for (int i = 0; i < g_things.coming_count; ++i) {
            if (g_things.coming[i].parts < kPictureParts) {
                way.ids.push_back(g_things.coming[i].id);
            }
        }
        way.follow = !now.empty();
    }
    if (!now.empty()) {
        into.insert(into.end(), kUnsettledBytes, kPicturesFollow);
        Put(into, now.data(), now.size());
    }
}

bool GivePictures(std::span<const unsigned char> bytes) {
    g_saved_pictures.clear();
    for (SavedPicture one; g_saved_pictures.size() < static_cast<std::size_t>(kPicturesWait) && Take(bytes, &one, 1);) {
        g_saved_pictures.push_back(one);
    }
    return bytes.empty();
}

// A save was loaded, alone or before a session opens: places got free since it was saved, so what waited goes in.
void PicturesLoaded() {
    CInventUserData *album = Album();
    int              place = -1;
    std::size_t      in = 0;
    while (album != nullptr && in < g_saved_pictures.size() && IntoAlbum(*album, g_saved_pictures[in].record, g_saved_pictures[in].pixels, place)) {
        ++in;
    }
    g_saved_pictures.erase(g_saved_pictures.begin(), g_saved_pictures.begin() + static_cast<std::ptrdiff_t>(in));
}

// ---- a player's own pictures in its own group (things.hpp; s9-photos-together) ----

namespace {
USER_PICTURE_INFO PhotoFrom(const PictureRecord &record) {
    USER_PICTURE_INFO photo{};
    photo.used = 1;
    photo.is_new = record.is_new != 0 ? 1 : 0;
    photo.map_no = record.map_no;
    photo.npc_no = record.npc_no;
    photo.monster_no = record.monster_no;
    photo.unk_8 = record.unk_8;
    photo.neta_id = record.neta_id;
    return photo;
}

// All of it is here: to the player's step on this frame; with no place free, or its step behind, it waits as another group's does.
void OwnAllIn(PlayerNo player, const OwnComing &own) {
    const PictureAsk        ask{PictureAskKind::kIn, own.town == 1, 0, 0};
    const USER_PICTURE_INFO photo = PhotoFrom(own.record);
    PlayerShot              picture;
    picture.made = picture.picture = true;
    std::memcpy(picture.record.data(), static_cast<const void *>(&photo), sizeof photo);
    std::memcpy(picture.pixels.data(), own.pixels, kPicturePixels);
    if (AlbumHasRoom() && KeepPicture(player, ask, &picture)) {
        return;
    }
    if (g_things.coming_count < kPicturesWait) {
        g_things.chain = Mix(g_things.chain, "picture", 7) | 1;
        PictureComing &one = g_things.coming[g_things.coming_count++];
        one.id = g_things.chain;
        one.whole = own.whole;
        one.record = own.record;
        one.parts = kPictureParts;
        std::memcpy(one.pixels, own.pixels, kPicturePixels);
        g_things.pictures_settle = true;
    } else {
        coop::LogLine("sync-items: player %d's picture past %d that wait: let go\n", player.number(), kPicturesWait);
    }
    SessionRow(player).user.acts_run += ask.act ? 1 : 0;
}
} // namespace

WorldThing SayOwnShot(const PlayerShotWord &shot) {
    WorldThing          thing{ThingSay::kOwnShot, 0, 0, shot.picture ? 1u : 0u, {}};
    const PictureRecord record = RecordIn(shot);
    std::memcpy(thing.bytes.data(), &record, sizeof record);
    return thing;
}

WorldThing SayOwnAsk(const PictureAsk &ask) {
    if (ask.kind == PictureAskKind::kSort) {
        return WorldThing{ThingSay::kOwnPictureSort, 0, static_cast<std::uint16_t>(ask.no), 0, {}};
    }
    const int  place = PicturePlace(ask.no, ask.whole);
    WorldThing thing{ThingSay::kOwnPictureOut, 0, 0, place >= 0 && g_things.begun ? g_things.pictures[place].id : 0, {}};
    std::memcpy(thing.bytes.data(), &ask.whole, sizeof ask.whole);
    return thing;
}

void SayOwnPicture(ThingsSaid &say, PlayerNo player, std::uint64_t serial, bool menus, const PlayerShot &picture) {
    const PictureRecord record = RecordIn(picture);
    OwnOnTheWay &own = g_own_on_the_way[player.row()]; // (for a save made meanwhile: TakeOwn)
    own.way.sent = serial;
    own.way.sent_act = menus;
    own.sent = SavedFrom(picture);
    SayLarge(say, ThingSay::kOwnPicture, ThingSay::kOwnPicturePart, menus ? 1 : 0, serial, record, WholeOfPicture(record, picture.pixels.data()), picture.pixels.data());
}

void PutOwnPicture(PlayerNo player, const WorldThing &thing) {
    OwnComing &own = g_things.own[player.row()];
    if (thing.say == ThingSay::kOwnShot) {
        PictureRecord record;
        std::memcpy(&record, thing.bytes.data(), sizeof record);
        const USER_PICTURE_INFO photo = PhotoFrom(record);
        PlayerShotWord          shot;
        shot.made = true;
        shot.picture = thing.id != 0;
        std::memcpy(shot.record.data(), static_cast<const void *>(&photo), sizeof photo);
        KeptShot(player) = shot;
        g_own_on_the_way[player.row()].way.shots += shot.picture ? 1 : 0;
        return;
    }
    if (thing.say == ThingSay::kOwnPictureOut || thing.say == ThingSay::kOwnPictureSort) { // (its menu's, each an act; a picture by its id)
        PictureAsk ask{PictureAskKind::kSort, true, thing.rev, 0};
        if (thing.say == ThingSay::kOwnPictureOut) {
            ask.kind = PictureAskKind::kOut;
            ask.no = PlaceOfPicture(thing.id);
            std::memcpy(&ask.whole, thing.bytes.data(), sizeof ask.whole);
        }
        if (!KeepPicture(player, ask, nullptr)) {
            coop::LogLine("sync-items: player %d's changes of the album past what its step holds: one let go\n", player.number());
            ++SessionRow(player).user.acts_run;
        }
        return;
    }
    if (thing.say == ThingSay::kOwnPicture) {
        const std::optional<LargeHead> head = HeadOf(thing);
        if (!head || thing.town > 1 || thing.id == own.serial || thing.id == own.done) {
            return; // (none, or told again: it goes on from the part it has)
        }
        own.serial = thing.id;
        own.whole = head->whole;
        own.record = head->record;
        own.town = thing.town;
        own.parts = 0;
        g_own_on_the_way[player.row()].way.Head(thing.id, own.town == 1);
        return;
    }
    if (own.serial == 0 || thing.id != own.serial || thing.rev != own.parts || own.parts >= kPictureParts) {
        return;
    }
    const std::size_t at = own.parts * kThingBytes;
    std::memcpy(own.pixels + at, thing.bytes.data(), std::min(kThingBytes, kPicturePixels - at));
    if (++own.parts < kPictureParts) {
        return;
    }
    const bool all_in = WholeOfPicture(own.record, own.pixels) == own.whole;
    for (std::size_t slot = 0; slot < beside::kImages; ++slot) {
        if (g_own_on_the_way[player.row()].way.Came(own.serial, slot) && all_in) {
            AfterSave(g_pictures_on_the_way.saves[slot], own.record, own.pixels);
        }
    }
    if (all_in) {
        OwnAllIn(player, own);
    } else { // (on every copy alike)
        coop::LogLine("sync-items: player %d's picture is not what its head says: refused\n", player.number());
        SessionRow(player).user.acts_run += own.town == 1 ? 1 : 0;
    }
    own.done = own.serial;
    own.serial = 0;
    own.parts = 0;
}

// ---- a test row's (things.hpp) ----

namespace {
constexpr unsigned kRowMark = 0x5A00; // (the first pixel of a made-up picture: this and its number)

void RowPixels(int number, unsigned char (&pixels)[kPicturePixels]) {
    std::uint64_t h = kHashFrom;
    for (std::size_t at = 0; at < kPicturePixels; at += sizeof h) {
        h = Mix(h, &number, sizeof number);
        std::memcpy(pixels + at, &h, sizeof h);
    }
    const auto mark = static_cast<std::uint16_t>(kRowMark | static_cast<unsigned>(number));
    std::memcpy(pixels, &mark, sizeof mark);
}
int RowNumber(const CInventUserData &album, int place) { // -1: none of a row's
    return album.photo[place].used != 0 && (album.photo_work[place][0] & 0xFF00u) == kRowMark ? album.photo_work[place][0] & 0xFF : -1;
}
} // namespace

void RowPictures(int from, int count) {
    CInventUserData *album = Album();
    for (int number = from; album != nullptr && number < from + count; ++number) {
        unsigned char pixels[kPicturePixels];
        RowPixels(number, pixels);
        int place = -1;
        (void)IntoAlbum(*album, PictureRecord{1, static_cast<std::int16_t>(number % 4), -1, -1, -1, 0}, pixels, place);
    }
}

void RowPicturesGone(int from, int count) {
    CInventUserData *album = Album();
    for (int place = 0; album != nullptr && place < kPictures; ++place) {
        if (const int number = RowNumber(*album, place); number >= from && number < from + count) {
            album->DeletePhotoData(place);
        }
    }
}

bool RowPicturesWait(int wait) {
    return g_things.begun && !Apart() && g_things.coming_count == wait &&
           std::all_of(g_things.coming, g_things.coming + wait, [](const PictureComing &one) { return one.parts == kPictureParts; });
}

int RowPicturesKept() {
    std::vector<unsigned char> bytes;
    SavePictures(bytes, 0);
    const std::vector<SavedPicture> before = std::move(g_saved_pictures);
    GivePictures(std::span<const unsigned char>(bytes).subspan(std::min(kUnsettledBytes, bytes.size())));
    int same = 0;
    for (int i = 0; i < std::min(g_things.coming_count, static_cast<std::int32_t>(g_saved_pictures.size())); ++i) {
        const SavedPicture &saved = g_saved_pictures[static_cast<std::size_t>(i)];
        same += WholeOfPicture(saved.record, saved.pixels) == g_things.coming[i].whole && saved.record.is_new == g_things.coming[i].record.is_new ? 1 : 0;
    }
    g_saved_pictures = before;
    return same;
}

std::string RowPicturesSaid() {
    const CInventUserData *album = Album();
    if (album == nullptr) {
        return {};
    }
    std::uint64_t has = 0, sum = kHashFrom;
    int           used = 0, marked = 0;
    for (int place = 0; place < kPictures; ++place) {
        const std::uint64_t whole = WholeAt(*album, place);
        sum = Mix(sum, &whole, sizeof whole);
        used += whole != 0 ? 1 : 0;
        marked += whole != 0 && album->photo[place].is_new != 0 ? 1 : 0;
        if (const int number = RowNumber(*album, place); number >= 0 && number < 64) {
            has |= 1ull << number;
        }
    }
    const auto coming = static_cast<int>(
        std::count_if(g_things.coming, g_things.coming + g_things.coming_count, [](const PictureComing &one) { return one.parts < kPictureParts; }));
    char line[160];
    std::snprintf(line, sizeof line, " used=%d new=%d has=%llx sum=%016llx wait=%d coming=%d", used, marked, static_cast<unsigned long long>(has),
                  static_cast<unsigned long long>(sum), g_things.coming_count - coming, coming);
    return line;
}

} // namespace coop::sync
