// seat_saves.cpp: seat_saves.hpp and the seam in the game's SaveSlotsRoot (recipe 2082). Jep, 2026-12-22.
#include "coop/lobby/seat_saves.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/lobby/game_api.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/small_files.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop::lobby {
namespace {

// LOCAL, lifetime: process. This copy's own disk, never read by the step.
struct SeatSaves {
    std::string           profile;      // its profile's folder name, "" none known
    std::filesystem::path folder;       // its saves folder, empty for the game's own
    std::set<std::filesystem::path> unread; // the folders beside it that could not be read, each said once
    SaveSlot              asked;        // the row the load screen asks about (CoopSeamSaveAsks)
};
SeatSaves g_seat_saves;

constexpr std::uintmax_t kLineMost = 160; // CONST. A folder name is 40 bytes of %XX at most: longer is not ours
// CONST. Windows' longest path (MAX_PATH less its end), and the longest number the game reads in a save's name (nine digits: save_slots.cpp
// SaveSlotNumber).
constexpr std::size_t kPathMost = 259;
constexpr int         kSaveNumberMost = 999'999'999;

// The room the longest file there needs past the folder: a separator, the game's own longest name of a save (its SaveSlotPath), our bags'
// ending (players bags.cpp BagsPath) and the game writer's while it writes (files.cpp TempPath: a point, 16 digits, ".tmp").
std::size_t FileRoom() {
    constexpr std::size_t kBags = sizeof(".coop-bags") - 1, kWriting = sizeof(".0123456789abcdef.tmp") - 1;
    return 1 + SaveSlotPath(kSaveNumberMost, true).filename().native().size() + kBags + kWriting;
}

// A name's folder of saves, the one place for every seat past the first.
std::filesystem::path NamedFolder(const std::string &name) {
    std::error_code             error;
    const std::filesystem::path root = std::filesystem::absolute(PathsSaveRoot(), error); // (whole, as its length is asked below)
    return (root / ".." / "local-p2" / "profiles" / name / "saves").lexically_normal();
}

std::filesystem::path KeptPath() {
    return PathsSaveRoot() / "coop_seat.txt";
}

std::string KeptProfile() {
    std::error_code      error;
    const std::uintmax_t size = std::filesystem::file_size(KeptPath(), error);
    if (error || size == 0 || size > kLineMost) {
        return "";
    }
    std::string text(static_cast<std::size_t>(size), ' ');
    const bool  whole = FilesRead(KeptPath(), text.data(), text.size()) == text.size();
    const bool  ours = std::all_of(text.begin(), text.end(), [](char c) { // (split ProfileFolder's letters: no way out of the folder)
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ' || c == '%';
    });
    return whole && ours ? text : std::string();
}

// A profile's folder where its name makes the path too long: the name's own number (FNV-1a, 64 bits) behind a '~', which no name's folder
// has, so it is still that profile's alone and the same at each start. Whatever its letters' case: that is one profile (profiles.hpp).
std::string ShortFolder(const std::string &profile) {
    std::uint64_t number = 0xCBF29CE484222325ull;
    for (const char c : profile) {
        number = (number ^ static_cast<unsigned char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c)) * 0x100000001B3ull;
    }
    char text[20];
    std::snprintf(text, sizeof text, "~%016llx", static_cast<unsigned long long>(number));
    return text;
}

// The folder is this profile's whatever comes: one that cannot be used makes a save fail, which the game's own save screen says, and never
// sends it to a folder another player's saves are in.
void Take(const std::string &profile, const char *whose) {
    g_seat_saves.profile = profile;
    std::error_code error;
    std::string     name = profile;
    if (NamedFolder(name).native().size() + FileRoom() > kPathMost || std::filesystem::exists(NamedFolder(ShortFolder(profile)), error)) { // (or was once, before the game's folder moved)
        name = ShortFolder(profile);
    }
    const std::filesystem::path folder = NamedFolder(name);
    g_seat_saves.folder = folder;
    std::filesystem::create_directories(folder, error); // (whole: the game's own FilesCreateDirectory makes one level)
    if (error) {
        SessionLine("split screen: the saves folder of profile " + profile + " cannot be used (" + error.message() + ", " +
                    std::to_string(folder.native().size()) + " letters): a save there fails");
        return;
    }
    SessionLine("split screen: this seat's saves are its " + std::string(whose) + " profile's: local-p2/profiles/" + name);
}

// The folders this pane's player may have saved in besides their own: every seat's past the first from before a lobby named it (whose those
// saves are nobody knows: each player of those seats finds them), and the profile's full-named and short one, whichever is not in use.
std::vector<std::filesystem::path> MoreFolders() {
    std::vector<std::filesystem::path> more{NamedFolder(g_seat_saves.profile), NamedFolder(ShortFolder(g_seat_saves.profile))};
    for (int view = 1; view < kMaxPlayers; view++) { // (each pane past the first: present split_window.cpp SeatFolder)
        more.push_back((NamedFolder("") / ".." / ".." / ".." / ("local-p" + std::to_string(view + 1)) / "saves").lexically_normal());
    }
    std::erase(more, g_seat_saves.folder);
    return more;
}

bool Added(const std::filesystem::path &save) {
    const std::vector<std::filesystem::path> more = MoreFolders();
    return std::find(more.begin(), more.end(), save.parent_path()) != more.end();
}

// One folder's saves put behind the list: its autosave, then its own in the order of their numbers. No list (a save screen's): they are
// only seen, so the game keeps the headers it read of them, and the save after it does not read each file whole again.
void ListMore(const std::filesystem::path &folder, std::vector<SaveSlot> *saves, std::set<std::filesystem::path> &seen,
              SaveSlotState (*header)(const std::filesystem::path &, SAVEDATA_INFO &)) {
    std::vector<SaveSlot> found;
    std::error_code       error;
    for (std::filesystem::directory_iterator at(folder, error), end; !error && at != end; at.increment(error)) {
        SaveSlot slot;
        slot.path = at->path();
        const std::string name = slot.path.filename().string();
        slot.autosave = name == SaveSlotAutosavePath().filename().string();
        slot.number = slot.autosave ? -1 : SaveSlotNumber(name, slot.second_card);
        if ((slot.number < 0 && !slot.autosave) || slot.path.extension() != ".json") {
            continue;
        }
        seen.insert(slot.path);
        if (saves == nullptr) {
            continue;
        }
        slot.state = header(slot.path, slot.info);
        if (slot.state != SaveSlotState::Unreadable) {
            slot.info.file_no = slot.number;
            found.push_back(slot);
        }
    }
    if (!error || error == std::errc::no_such_file_or_directory) {
        g_seat_saves.unread.erase(folder);
    } else if (g_seat_saves.unread.insert(folder).second) {
        SessionLine("split screen: the saves in " + PathsDisplay(folder) + " are not all listed (" + error.message() + ")");
    }
    if (saves == nullptr) {
        return;
    }
    std::sort(found.begin(), found.end(), [](const SaveSlot &a, const SaveSlot &b) { return std::pair(a.number, a.second_card) < std::pair(b.number, b.second_card); });
    saves->insert(saves->end(), found.begin(), found.end());
}

} // namespace

void SeatSavesStart(bool past_first_pane) {
    if (const std::string kept = past_first_pane && g_seat_saves.profile.empty() ? KeptProfile() : std::string(); !kept.empty()) {
        Take(kept, "last");
    }
}

void SeatSavesAre(const std::string &profile_folder) {
    if (profile_folder.empty() || profile_folder == g_seat_saves.profile) {
        return;
    }
    Take(profile_folder, "lobby");
    small_files::Write(KeptPath(), profile_folder, [](bool written, long long) { // (read at the next start alone: KeptProfile)
        if (!written) {
            SessionLine("split screen: this seat's profile was not kept for its next start");
        }
    });
}

} // namespace coop::lobby

// (The twins are read here, at each ask: a row's switches are held off until its moment's tick, after its lobby named the seats.)
const CoopPathChar *CoopSeamSeatSaves() {
    const std::filesystem::path &folder = coop::lobby::g_seat_saves.folder;
    const bool by_seat = coop::SwitchOn(coop::TestSwitch::kSplitSavesBySeat) || coop::SwitchOn(coop::TestSwitch::kSplitSavesShared);
    return folder.empty() || by_seat ? nullptr : folder.c_str();
}

// (No folder named, or a twin that leaves the seat its own: the game's list is whole as it is.)
void CoopSeamSavesListed(std::vector<SaveSlot> *saves, std::set<std::filesystem::path> *seen, bool load,
                         SaveSlotState (*header)(const std::filesystem::path &, SAVEDATA_INFO &)) {
    if (CoopSeamSeatSaves() == nullptr || coop::SwitchOn(coop::TestSwitch::kSplitSavesUnlisted) ||
        (!load && coop::SwitchOn(coop::TestSwitch::kSplitSavesReread))) {
        return;
    }
    for (const std::filesystem::path &folder : coop::lobby::MoreFolders()) {
        coop::lobby::ListMore(folder, load ? saves : nullptr, *seen, header);
    }
}

void CoopSeamSaveHeaderRead(const CoopPathChar *save) {
    CT_LOG_DEBUG(Save, "save slots: header read {}", PathsDisplay(std::filesystem::path(save)));
}

bool CoopSeamSaveAdded(const CoopPathChar *save) {
    return CoopSeamSeatSaves() != nullptr && !coop::SwitchOn(coop::TestSwitch::kSplitSavesNewest) && coop::lobby::Added(save);
}

// (The game asks by the row it is handed and loads by the row in its list: the autosave it loads is still one, with its place.)
void CoopSeamSaveAsks(const SaveSlot **entry) {
    if (*entry == nullptr || !(*entry)->autosave || CoopSeamSeatSaves() == nullptr || !coop::lobby::Added((*entry)->path) ||
        coop::SwitchOn(coop::TestSwitch::kSplitSavesUnasked)) {
        return;
    }
    SaveSlot &asked = coop::lobby::g_seat_saves.asked;
    asked = **entry;
    asked.autosave = false;
    *entry = &asked;
    coop::lobby::SessionLine("split screen: asked before the load of an autosave from another folder: " + PathsDisplay(asked.path));
}
