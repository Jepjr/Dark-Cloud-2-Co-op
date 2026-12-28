// icon_sheets.ipp: the menus' two icon sheets, recoloured on the reader thread and entered by the frame that opens a page (part of
// body_files.cpp). Jep, 2026-12-27.
// The port has no colour tables: a page that shows items makes six recoloured copies of the two sheets as it opens (menu_icons.cpp
// MallocPallet: lit, grey and brown), pixel by pixel, some 20 MB, the same each time. So the reader makes them from its own copy of the
// sheets' pixels, by the port's own arithmetic, and the frame takes them. What the frame enters, the port owns and frees with its page, so
// a set is given once and the reader makes it again at the next step of the world.
// A set is of the pixels it was made from: the frame compares those with the sheet it is about to recolour, byte for byte. Another disc's,
// a mod's or a language's sheet, or one drawn on, is not the same: then the kept ones go, the frame recolours as before, and the reader
// starts from what the frame had.

using Levels = std::vector<std::vector<std::uint8_t>>;

constexpr int                             kIconColours = 3; // MgTextureColorMode's first three: a page's (the fourth is the party's own)
constexpr std::array<std::string_view, 2> kIconSheetNames{"wepicon", "itemicon"};

// A sheet's pixels: its levels as the port keeps them, its size there and in the game, and (once recoloured) the port's two copies of that size.
struct SheetPixels {
    Levels        levels;
    Levels        logical;
    Levels        baseline;
    std::uint32_t physical_width = 0;
    std::uint32_t physical_height = 0;
    int           width = 0;
    int           height = 0;
};
struct IconSheet {
    std::shared_ptr<const SheetPixels>                    source; // its levels alone, and its sizes: read only from then on
    std::array<std::optional<SheetPixels>, kIconColours> made;
};
// LOCAL, lifetime: process. By the sheet's name; what two threads look at under the lock, never held while pixels are made.
struct IconSheets {
    std::mutex                                 lock;
    std::map<std::string, IconSheet, std::less<>> sheets;
    bool                                       asked = false; // the reader is to make what is missing, and has not begun
};
IconSheets g_icons;

// LOCAL, lifetime: process. The logical pixels handed over last, and where to: the port's MakeLogicalPixels, called on them next, has nothing
// left to make (CoopSeamLogicalPixelsMade). Of the thread's own, for the reader runs that routine too.
struct HandedOver {
    const void *where = nullptr;
    const void *pixels = nullptr;
};
thread_local HandedOver g_pixels_handed;

// LOCAL, lifetime: process. Of the thread's own too: since when the frame recolours a sheet the reader was not done with.
thread_local std::optional<std::chrono::steady_clock::time_point> g_late_sheet;

bool IsIconSheet(std::string_view name) {
    return std::ranges::find(kIconSheetNames, name) != kIconSheetNames.end();
}

// The reader has read a sheet with its document: its own copy of the pixels, to make the six from.
void IconSheetRead(const texture_catalog::Entry &entry) {
    if (entry.type != "texture" || !IsIconSheet(entry.name) || SwitchOn(TestSwitch::kIconSheetsInFrame)) {
        return;
    }
    {
        const std::lock_guard<std::mutex> held(g_icons.lock);
        if (const auto found = g_icons.sheets.find(entry.name); found != g_icons.sheets.end() && found->second.source != nullptr) {
            return; // (another document's of the same name, or the frame's own by now)
        }
    }
    datapacks::DecodedTexture decoded;
    std::string               error;
    if (!datapacks::Decode(entry, 0, decoded, error)) {
        return; // (the frame that enters it says why)
    }
    auto source = std::make_shared<SheetPixels>();
    source->levels = std::move(decoded.levels);
    source->physical_width = decoded.width;
    source->physical_height = decoded.height;
    source->width = entry.width;
    source->height = entry.height;
    const std::lock_guard<std::mutex> held(g_icons.lock);
    IconSheet                        &sheet = g_icons.sheets[entry.name];
    if (sheet.source == nullptr) {
        sheet.source = std::move(source);
    }
}

// The reader makes what is missing, one copy at a time.
void MakeIconSheets() {
    const auto began = std::chrono::steady_clock::now();
    int        made = 0;
    {
        const std::lock_guard<std::mutex> held(g_icons.lock);
        g_icons.asked = false;
    }
    for (const std::string_view name : kIconSheetNames) {
        for (int mode = 0; mode < kIconColours; ++mode) {
            std::shared_ptr<const SheetPixels> source;
            {
                const std::lock_guard<std::mutex> held(g_icons.lock);
                const auto                        found = g_icons.sheets.find(name);
                if (found == g_icons.sheets.end() || found->second.source == nullptr || found->second.made[mode]) {
                    continue;
                }
                source = found->second.source;
            }
            SheetPixels copy = *source;
            CoopRecolour(copy.levels, copy.logical, copy.baseline, copy.physical_width, copy.physical_height, copy.width, copy.height, mode);
            const std::lock_guard<std::mutex> held(g_icons.lock);
            if (IconSheet &sheet = g_icons.sheets.find(name)->second; sheet.source == source) { // (else the frame had another meanwhile)
                sheet.made[mode] = std::move(copy);
                ++made;
            }
        }
    }
    if (made > 0) {
        const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began);
        LogLine("players: %d recoloured icon sheets made ahead in %lld ms\n", made, static_cast<long long>(took.count()));
    }
}

// Whether the reader is to be asked for them: one is missing that it can make, and it was not asked yet.
bool IconSheetsWanted() {
    if (SwitchOn(TestSwitch::kIconSheetsInFrame)) {
        return false;
    }
    const std::lock_guard<std::mutex> held(g_icons.lock);
    const bool                        missing = std::ranges::any_of(g_icons.sheets, [](const auto &one) {
        return one.second.source != nullptr && !std::ranges::all_of(one.second.made, [](const auto &made) { return made.has_value(); });
    });
    return missing && !std::exchange(g_icons.asked, true);
}

// The kept copy of that sheet in that colour, if it is of the very pixels the game has now.
std::optional<SheetPixels> TakeIconSheet(const mgCTexture &sheet, int mode, const Levels &now, std::uint32_t physical_width, std::uint32_t physical_height) {
    const std::lock_guard<std::mutex> held(g_icons.lock);
    IconSheet                        &kept = g_icons.sheets[sheet.name];
    if (kept.source == nullptr || kept.source->width != sheet.width || kept.source->height != sheet.height || kept.source->physical_width != physical_width ||
        kept.source->physical_height != physical_height || kept.source->levels != now) {
        LogLine("players: the icon sheet %s is %s: the frame recolours it, the reader starts from it\n", sheet.name,
                kept.source == nullptr ? "not read ahead" : "not the one read ahead");
        auto source = std::make_shared<SheetPixels>();
        source->levels = now;
        source->physical_width = physical_width;
        source->physical_height = physical_height;
        source->width = sheet.width;
        source->height = sheet.height;
        kept = IconSheet{std::move(source), {}};
        return std::nullopt;
    }
    if (!kept.made[mode]) {
        g_late_sheet = std::chrono::steady_clock::now();
    }
    return std::exchange(kept.made[mode], std::nullopt);
}
