// lang_data_row.cpp: PAL's step data compared across its five languages, for the row (debug\test\tests\test_hello.py
// test_hello_language_data_town; DCO2-NEW-coop-s7-pal-lang). Jep, 2026-12-14. Test hook only: with DC2_ROW_LANGDATA unset it
// reads nothing. Two copies of a session may play in different languages (each its own, the PAL boot's select), so a number
// the step reads must not depend on the copy's language: this reads every file PAL holds once a language whose numbers the
// step reads, through the game's own loaders (native_config::ReadGame, as LoadNPCCfg and LoadEditAnalyzeData read theirs;
// LoadFile2, as EditLoop reads a map's part info: the install's data, read only), and compares the five with the text taken out.
//   DC2_ROW_LANGDATA=<c>  copy c compares, once, at its first row tick: npc<N>.cfg.json (the party characters, LoadNPCCfg: every field but
//                         name and model), geo<N>.cfg.json (the Georama analysis, LoadEditAnalyzeData: every value but text),
//                         map/map<N>.cfg.json (the map table, LoadMapName: every field but name and title, its paths one
//                         mark; the step finds a map's number and kind in it), and each Georama map's <map><N>.gpi (its part
//                         info, LoadEditInfo's tags: every tag line but PARTS_NAME and PARTS_COMMENT, its strings out); N is
//                         the language, 1 English to 5 Spanish. A file in no language's data is the same in all: the game's
//                         own read finds it in none (PAL's data holds no .gpi: EditLoop then reads the map's one <map>.cfg.json).
// Lines (DC2_ROW_LOG): "row: langdata maps=<n> georama=<n>" the map table as the boot loaded it; "row: langdata group=<kind>:<file>
// languages=<n> same=<0|1>" a group, with " absent" when no language has it, " first=<N>: <where>" when one differs from the first
// language's, " missing=<N>[,<N>...]" when some languages have it and these do not (a difference); then "row: langdata result
// groups=<n> differ=<n>". Twin language-data-planted: language 3's npc file has its first number changed before the compare
// (its group says same=0). At the first row tick, not the copy's start: a copy loading a moment holds every switch until the
// moment's tick (SwitchesHold), so a compare at its start could not show its twin (job 15792: the twin stayed green).
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

constexpr int kFirstLanguage = 1, kLastLanguage = 5; // (PAL's select: English, French, German, Italian, Spanish)

// LOCAL, lifetime: process. Whether this copy has compared (once, at its first row tick).
bool g_compared = false;

bool Read(const std::string &path, std::string *bytes) {
    std::string name = path;
    int         size = 0;
    if (LoadFile2(name.data(), {}, &size, LOAD_FILE_SIZE) == 0 || size <= 0) {
        return false;
    }
    std::vector<u8> buffer(static_cast<std::size_t>(size));
    if (LoadFile2(name.data(), std::span<u8>(buffer), &size, 0) == 0) {
        return false;
    }
    bytes->assign(reinterpret_cast<const char *>(buffer.data()), static_cast<std::size_t>(size));
    return true;
}

// A JSON value with its text out: the names, models, comments, texts and titles dropped, every other string one mark.
nlohmann::json Numbers(const nlohmann::json &value) {
    if (value.is_object()) {
        nlohmann::json out = nlohmann::json::object();
        for (auto it = value.begin(); it != value.end(); ++it) {
            const std::string &key = it.key();
            if (key != "name" && key != "model" && key != "comment" && key != "text" && key != "title") {
                out[key] = Numbers(it.value());
            }
        }
        return out;
    }
    if (value.is_array()) {
        nlohmann::json out = nlohmann::json::array();
        for (const nlohmann::json &item : value) {
            out.push_back(Numbers(item));
        }
        return out;
    }
    return value.is_string() ? nlohmann::json("S") : value;
}

// The planted difference (the twin): the first number found, plus one.
bool Plant(nlohmann::json &value) {
    if (value.is_number_integer()) {
        value = value.get<long long>() + 1;
        return true;
    }
    if (value.is_number()) {
        value = value.get<double>() + 1.0;
        return true;
    }
    for (nlohmann::json &item : value) {
        if ((item.is_structured() || item.is_number()) && Plant(item)) {
            return true;
        }
    }
    return false;
}

// A .gpi's tag lines (cp932 text): strings one mark (a lead byte's trail byte skipped), comments out, PARTS_NAME and
// PARTS_COMMENT out, blanks squeezed.
std::vector<std::string> Tags(const std::string &bytes) {
    std::string plain;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] != '"') {
            plain += bytes[i];
            continue;
        }
        for (++i; i < bytes.size() && bytes[i] != '"'; ++i) {
            const auto byte = static_cast<unsigned char>(bytes[i]);
            if ((byte >= 0x81 && byte <= 0x9F) || (byte >= 0xE0 && byte <= 0xFC) || byte == '\\') {
                ++i; // (a two-byte character's trail, or an escaped one)
            }
        }
        plain += 'S';
    }
    std::vector<std::string> tags;
    std::size_t              start = 0;
    while (start <= plain.size()) {
        std::size_t end = plain.find('\n', start);
        end = end == std::string::npos ? plain.size() : end;
        std::string line = plain.substr(start, end - start);
        start = end + 1;
        line = line.substr(0, line.find("//"));
        std::string squeezed;
        for (char c : line) {
            const bool blank = c == ' ' || c == '\t' || c == '\r';
            if (!blank || (!squeezed.empty() && squeezed.back() != ' ')) {
                squeezed += blank ? ' ' : c;
            }
        }
        while (!squeezed.empty() && squeezed.back() == ' ') {
            squeezed.pop_back();
        }
        std::size_t name = 0; // (the tag: the line's first word)
        while (name < squeezed.size() && (std::isalnum(static_cast<unsigned char>(squeezed[name])) != 0 || squeezed[name] == '_')) {
            ++name;
        }
        const std::string tag = squeezed.substr(0, name);
        if (!squeezed.empty() && tag != "PARTS_NAME" && tag != "PARTS_COMMENT") {
            tags.push_back(squeezed);
        }
    }
    return tags;
}

std::string Where(const std::vector<std::string> &a, const std::vector<std::string> &b) {
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        if (a[i] != b[i]) {
            return "line " + std::to_string(i + 1) + ": " + a[i].substr(0, 80) + " / " + b[i].substr(0, 80);
        }
    }
    return std::to_string(a.size()) + " / " + std::to_string(b.size()) + " lines";
}

struct Audit {
    std::FILE *log = nullptr;
    int        groups = 0;
    int        differ = 0;
};

void Line(Audit &audit, const std::string &text) {
    std::fprintf(audit.log, "%s\n", text.c_str());
    std::fflush(audit.log);
}

// One group: the file of each language (path_of(N)), a configuration document of that kind (document: its kind, as the
// game's loader asks it) or a map's part info (tag lines).
template <class PathOf> void Group(Audit &audit, const char *kind, const std::string &file, PathOf path_of, const char *document) {
    std::vector<std::pair<int, std::vector<std::string>>> each;
    std::string                                           missing; // (the languages whose file the data does not hold)
    for (int language = kFirstLanguage; language <= kLastLanguage; ++language) {
        const std::string path = path_of(language);
        if (document == nullptr) {
            std::string bytes;
            if (Read(path, &bytes)) {
                each.emplace_back(language, Tags(bytes));
            } else {
                missing += (missing.empty() ? "" : ",") + std::to_string(language);
            }
            continue;
        }
        const std::optional<nlohmann::json> doc =
            native_config::ReadGame<nlohmann::json>(path.c_str(), document, [](const nlohmann::json &read) { return read; });
        if (!doc) {
            missing += (missing.empty() ? "" : ",") + std::to_string(language);
            continue;
        }
        nlohmann::json numbers = Numbers(*doc);
        if (language == 3 && std::string(kind) == "npc" && coop::SwitchOn(coop::TestSwitch::kLanguageDataPlanted)) {
            Plant(numbers);
        }
        std::vector<std::string> lines; // (one line a top-level entry: where they part is named by its index)
        if (numbers.is_object() || numbers.is_array()) {
            for (const nlohmann::json &item : numbers) {
                lines.push_back(item.dump());
            }
        } else {
            lines.push_back(numbers.dump());
        }
        each.emplace_back(language, lines);
    }
    ++audit.groups;
    const std::string head = "row: langdata group=" + std::string(kind) + ":" + file + " languages=" + std::to_string(each.size());
    if (each.empty()) { // (in no language: the game's own read finds it in none, alike)
        Line(audit, head + " same=1 absent");
        return;
    }
    if (!missing.empty()) {
        ++audit.differ;
        Line(audit, head + " same=0 missing=" + missing);
        return;
    }
    std::string first;
    for (const auto &[language, lines] : each) {
        if (first.empty() && lines != each.front().second) {
            first = " first=" + std::to_string(language) + ": " + Where(each.front().second, lines);
        }
    }
    audit.differ += first.empty() ? 0 : 1;
    Line(audit, head + " same=" + (first.empty() ? "1" : "0") + first);
}

} // namespace

void coop::testhooks::RowLanguageDataFrame(long long row_tick) {
    const char *copy = std::getenv("DC2_ROW_LANGDATA");
    const char *log = std::getenv("DC2_ROW_LOG");
    if (g_compared || copy == nullptr || std::atoi(copy) != ThisCopy() || log == nullptr || *log == '\0' ||
        (std::getenv("DC2_MOMENT_LOAD") != nullptr && row_tick < 1)) { // (a moment's copy: from its first row tick, the switches let go)
        return;
    }
    g_compared = true;
    Audit audit;
    audit.log = std::fopen(log, "a");
    if (audit.log == nullptr) {
        return;
    }
    Group(audit, "npc", "npc<N>.cfg.json", [](int n) { return "npc" + std::to_string(n) + ".cfg.json"; }, "party_characters");
    Group(audit, "geo", "geo<N>.cfg.json", [](int n) { return "geo" + std::to_string(n) + ".cfg.json"; }, "georama_analysis");
    Group(audit, "map", "map/map<N>.cfg.json", [](int n) { return "map/map" + std::to_string(n) + ".cfg.json"; }, "map_names");
    int maps = 0, georama = 0;
    for (int map = 0; GetMapType(map) != -1; ++map) { // (the map table, as the boot loaded it: its Georama towns)
        ++maps;
        if (GetMapType(map) == MAP_TYPE_GEORAMA) {
            ++georama;
            const std::string path = dc2::world::MapPath(GetMapName(map, nullptr));
            Group(audit, "gpi", path + "<N>.gpi", [&path](int n) { return path + std::to_string(n) + ".gpi"; }, nullptr);
        }
    }
    Line(audit, "row: langdata maps=" + std::to_string(maps) + " georama=" + std::to_string(georama));
    Line(audit, "row: langdata result groups=" + std::to_string(audit.groups) + " differ=" + std::to_string(audit.differ));
    std::fclose(audit.log);
}

// The Hello's scripts row (hello_row.cpp, DC2_HELLO_ROW=scripts, copy 2; here, for windows.h and the game both name a RECT):
// the exe's scripts in a folder of its own, one of them changed (the wolf form walks twice as fast).
std::string coop::testhooks::HelloRowOwnScripts() {
    namespace fs = std::filesystem;
    constexpr const char *kChanged = "dungeon/act_script/wolf_form.luau";
    constexpr const char *kWas = "action.set_move_speed(3.2)";
    const fs::path        from = PathsExecutable().parent_path() / "scripts";
    const fs::path        to = fs::current_path() / "scripts";
    std::error_code       error;
    int                   files = 0;
    for (auto at = fs::recursive_directory_iterator(from, error); !error && at != fs::recursive_directory_iterator(); at.increment(error)) {
        const fs::path file = to / at->path().lexically_relative(from);
        if (at->is_directory()) {
            fs::create_directories(file, error);
        } else {
            fs::copy_file(at->path(), file, fs::copy_options::overwrite_existing, error);
            ++files;
        }
    }
    std::string text;
    {
        std::ifstream in(to / kChanged, std::ios::binary | std::ios::ate); // (by its size: state\script_files.cpp Bytes says why)
        text.resize(in ? static_cast<std::size_t>(in.tellg()) : 0);
        in.seekg(0);
        in.read(text.data(), static_cast<std::streamsize>(text.size()));
    }
    const std::size_t found = text.find(kWas);
    if (!error && found != std::string::npos) {
        text.replace(found, std::string(kWas).size(), "action.set_move_speed(6.4)");
        std::ofstream(to / kChanged, std::ios::binary) << text;
    }
    luau_runtime::SetScriptsRoot(to);
    static_cast<void>(luau_runtime::ModuleForScript("event/coop-none.stb")); // (the game finds its scripts there now)
    return "files=" + std::to_string(files) + " changed=" + (!error && found != std::string::npos ? kChanged : "none");
}
