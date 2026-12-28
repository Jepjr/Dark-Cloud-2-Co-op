// view/picture_files.cpp: see picture_files.hpp. Jep, 2026-12-27.
#include "coop/view/picture_files.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "coop/core/log_line.hpp"
#include "coop/view/game_api.hpp"

namespace coop::ui {
namespace {

// LOCAL, lifetime: process. The one reader. `busy` hands over the rest: while it is set the thread alone writes `faces` and reads nothing
// else here; while it is not, all of it is the game's thread's.
struct PictureReader {
    std::atomic<bool> busy{false};
    std::atomic<bool> font{false};
    FacesRead         faces;
    int               language = -1; // the one last asked for (-1: none yet)
    PictureFiles      stage = PictureFiles::Reading;
    std::jthread      thread;
};
PictureReader g_reader;

// On the thread, one part of the work; only while it is not busy, so the thread before has ended or is about to: nothing is waited for.
void Start(std::function<void()> work) {
    // (asked for while the game runs, so it runs before the port's own tables, made before main, go at the process's end: body_files.cpp)
    static const int at_end = std::atexit([] { g_reader.thread = std::jthread(); });
    static_cast<void>(at_end);
    g_reader.busy.store(true, std::memory_order_release);
    g_reader.thread = std::jthread([work = std::move(work)] {
        work();
        g_reader.busy.store(false, std::memory_order_release);
    });
}

// The first of these files that is a JSON document, as the port takes them: the highest datapack's first.
nlohmann::json Document(const std::vector<vfs::Ref> &files) {
    for (const vfs::Ref &file : files) {
        std::vector<std::uint8_t> bytes;
        if (datapacks::ReadFileBytes(file, bytes)) {
            if (nlohmann::json document = nlohmann::json::parse(bytes, nullptr, false); !document.is_discarded()) {
                return document;
            }
        }
    }
    return {};
}

// The layout document's texture rows (name, rect, the sheet they are on) and its parts named fc<chr> (their texture's name).
struct LayoutScan {
    struct Row {
        std::string name, sheet;
        int         rect[4]{};
    };
    std::vector<Row> rows;
    std::string      part_texture[HeroId::kCount];
};

void Scan(const nlohmann::json &node, const std::string &sheet, LayoutScan &out) {
    if (node.is_array()) {
        for (const auto &item : node) {
            Scan(item, sheet, out);
        }
        return;
    }
    if (!node.is_object()) {
        return;
    }
    std::string here = sheet;
    if (auto found = node.find("sheet"); found != node.end() && found->is_string()) {
        here = found->get<std::string>();
    }
    const auto name = node.find("name");
    const auto rect = node.find("rect");
    if (name != node.end() && name->is_string() && rect != node.end() && rect->is_array() && rect->size() == 4) {
        LayoutScan::Row row;
        row.name = name->get<std::string>();
        row.sheet = here;
        for (int i = 0; i < 4; ++i) {
            row.rect[i] = (*rect)[static_cast<std::size_t>(i)].is_number() ? (*rect)[static_cast<std::size_t>(i)].get<int>() : 0;
        }
        out.rows.push_back(row);
    }
    const auto texture = node.find("texture");
    if (name != node.end() && name->is_string() && texture != node.end() && texture->is_string()) {
        const std::string part = name->get<std::string>();
        for (int chr = 0; chr < HeroId::kCount; ++chr) {
            if (part == "fc" + std::to_string(chr) && out.part_texture[chr].empty()) {
                out.part_texture[chr] = texture->get<std::string>();
            }
        }
    }
    for (const auto &item : node.items()) {
        Scan(item.value(), here, out);
    }
}

// The Character page's pack, chrchg0.pac, in the language's folder of the menu's files (menucommon.cpp MenuFilePath: the last language
// has the English one's), and its members as asset_directory.cpp finds them: a texture's document where pack.json says it is.
FacesRead ReadFaces(int language) {
    constexpr const char *kSheet = "chr_bg.json";
    const std::string     pack = "menu/" + std::to_string(language == 6 ? 1 : language) + "/chrchg0.pac/";
    FacesRead             read;
    read.document = pack + kSheet;
    const nlohmann::json members = Document(datapacks::Candidates(pack + "pack.json"));
    if (members.contains("texture_members")) {
        for (const nlohmann::json &member : members.at("texture_members")) {
            if (vfs::FoldKey(member.at("name").get<std::string>()) == kSheet) {
                read.document = member.at("path").get<std::string>();
            }
        }
    }
    static_cast<void>(Document(datapacks::Candidates(read.document))); // (read once here, so the frame's look-up of it goes to no disk)
    LayoutScan scan;
    Scan(Document(datapacks::GameplayCandidates(pack + "chrchg.cfg.json")), "", scan);
    for (int chr = 0; chr < HeroId::kCount; ++chr) {
        for (const LayoutScan::Row &row : scan.rows) {
            if (row.name == scan.part_texture[chr] && !scan.part_texture[chr].empty()) {
                read.face[chr] = {row.sheet, row.rect[0], row.rect[1], row.rect[2], row.rect[3]};
                break;
            }
        }
    }
    return read;
}

FacesRead ReadFacesOrNone(int language) {
    try {
        return ReadFaces(language);
    } catch (const std::exception &fault) { // (a datapack's file may be anything: no face of it is drawn)
        LogLine("view: the party rows' faces not read: %s\n", fault.what());
        return {};
    }
}

// The font the party's letters are drawn in (font.cpp FaceOf, the message text's): its first open is what costs (DCO-246), so that is here.
void ReadFontFile() {
    std::vector<std::uint8_t> bytes;
    static_cast<void>(datapacks::ReadFileBytes(PathsExecutable().parent_path() / "fonts" / "ChronicleTwoMessage-Regular.ttf", bytes));
    g_reader.font.store(true, std::memory_order_release);
}

} // namespace

PictureFiles LookAtPictureFiles(int language) {
    PictureReader &r = g_reader;
    if (r.busy.load(std::memory_order_acquire)) {
        return PictureFiles::Reading;
    }
    if (r.language != language) {
        r.language = language;
        r.stage = PictureFiles::Read; // (what it is once the thread is done)
        r.faces = {};
        Start([language] {
            if (!FontFileRead()) {
                ReadFontFile();
            }
            g_reader.faces = ReadFacesOrNone(language);
        });
        return PictureFiles::Reading;
    }
    return r.stage;
}

const FacesRead &FacesAhead() {
    return g_reader.faces;
}

void DecodeAhead(const texture_catalog::Source *sheet) {
    g_reader.stage = PictureFiles::Decoded;
    if (sheet == nullptr) {
        return;
    }
    Start([sheet] { // (the table keeps its documents at their places till the port reads its data anew, at its start alone)
        std::vector<const texture_catalog::Entry *> entries;
        for (const texture_catalog::Entry &entry : sheet->entries) {
            if (entry.type != "cfg") {
                entries.push_back(&entry);
            }
        }
        datapacks::PrefetchEntries(entries);
    });
}

bool FontFileRead() {
    return g_reader.font.load(std::memory_order_acquire);
}

} // namespace coop::ui
