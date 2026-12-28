// lang_data_row.cpp: the files the Hello's rows make for their copies (hello_row.cpp): the scripts' folder and the data packs.
// Jep, 2026-12-14. Test hook only. Here, for windows.h and the game both name a RECT.
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "coop/seam/coop_seam.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

// The number HelloRowPack changes: the first one found, plus one.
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

} // namespace

// The Hello's scripts row (hello_row.cpp, DC2_HELLO_ROW=scripts, copy 2): the exe's scripts in a folder of its own, one of them changed (the wolf form walks twice as fast).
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

// A pack mounted and told by the seams as datapacks::Load does it (datapacks.cpp); false: it cannot be opened, and the packs are off.
bool coop::testhooks::RowTellPack(const std::filesystem::path &pack) {
    CoopSeamDataPack(pack.c_str(), nullptr);
    try {
        CoopSeamDataPack(pack.c_str(), std::filesystem::is_directory(pack) ? vfs::OpenDirectory(pack, true) : ArchiveMountOpen(pack));
        return true;
    } catch (const std::exception &) {
        CoopSeamDataPacksOff();
        return false;
    }
}

namespace {

using PackFiles = std::vector<std::pair<std::string, std::string>>; // each file's name and bytes

// A ZIP archive of the files, stored as they are.
std::string Zip(const PackFiles &files) {
    std::string out, directory;
    const auto  put = [](std::string &to, std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) {
            to += static_cast<char>((value >> (8 * i)) & 0xFF);
        }
    };
    for (const auto &[name, bytes] : files) {
        std::uint32_t crc = 0xFFFFFFFFu;
        for (const char c : bytes) {
            crc ^= static_cast<unsigned char>(c);
            for (int bit = 0; bit < 8; ++bit) {
                crc = (crc >> 1) ^ ((crc & 1u) != 0 ? 0xEDB88320u : 0u);
            }
        }
        std::string same; // (what the file's header and the directory both say)
        put(same, 20, 2);
        put(same, 0, 4);                  // flags, stored
        put(same, 0x5D9B0000u, 4);        // its time: 2026-12-27, midnight
        put(same, ~crc, 4);
        put(same, static_cast<std::uint32_t>(bytes.size()), 4);
        put(same, static_cast<std::uint32_t>(bytes.size()), 4);
        put(same, static_cast<std::uint32_t>(name.size()), 4); // ... and no extra field
        const auto at = static_cast<std::uint32_t>(out.size());
        put(out, 0x04034B50u, 4);
        out += same + name + bytes;
        put(directory, 0x02014B50u, 4);
        put(directory, 20, 2);
        directory += same;
        put(directory, 0, 4); // no comment, the first disk
        put(directory, 0, 2);
        put(directory, 0, 4);
        put(directory, at, 4);
        directory += name;
    }
    const auto at = static_cast<std::uint32_t>(out.size()), size = static_cast<std::uint32_t>(directory.size());
    out += directory;
    put(out, 0x06054B50u, 4);
    put(out, 0, 4);
    put(out, static_cast<std::uint32_t>(files.size()), 2);
    put(out, static_cast<std::uint32_t>(files.size()), 2);
    put(out, size, 4);
    put(out, at, 4);
    put(out, 0, 2);
    return out;
}

} // namespace

// The party characters with one number changed, as a mod's author would make it: copy 1's a folder with a readme. Copy 2's by the mode:
//   pack-same     a zip: the same values laid out another way with other line ends, another readme and a picture of its own
//   pack-value    a folder as copy 1's, that number one more
//   pack-unread   a zip that is none
std::string coop::testhooks::HelloRowPack(const std::string &mode) {
    namespace fs = std::filesystem;
    constexpr const char     *kDocument = "gameplay/npc1.cfg.json";
    const bool                second = ThisCopy() == 2;
    std::vector<std::uint8_t> bytes;
    if (!vfs::Read(vfs::Find(datapacks::Base(), kDocument), bytes)) {
        return "no document";
    }
    nlohmann::json document = nlohmann::json::parse(bytes.begin(), bytes.end(), nullptr, false);
    bool           planted = Plant(document);
    if (second && mode == "pack-value") {
        planted = Plant(document) && planted;
    }
    const bool zip = second && mode != "pack-value";
    PackFiles  files{{kDocument, document.dump(zip ? 4 : 2) + "\n"}, {"readme.txt", zip ? "Unpack me anywhere.\n" : "Put me in datapacks.\n"}};
    if (zip) {
        std::string lines;
        for (const char c : files[0].second) {
            lines += c == '\n' ? "\r\n" : std::string(1, c);
        }
        files[0].second = lines;
        files.emplace_back("textures/row/own.png", "a picture of this player's own");
    }
    const fs::path  pack = fs::current_path() / (zip ? "row-pack.zip" : "row-pack");
    std::error_code error;
    if (zip) {
        std::ofstream(pack, std::ios::binary) << (mode == "pack-unread" ? "no archive at all\n" : Zip(files));
    } else {
        for (const auto &[name, text] : files) {
            fs::create_directories((pack / name).parent_path(), error);
            std::ofstream(pack / name, std::ios::binary) << text;
        }
    }
    const bool mounted = RowTellPack(pack);
    return std::string("kind=") + (zip ? "zip" : "folder") + " files=" + std::to_string(files.size()) + " planted=" + (planted ? "1" : "0") +
           " mounted=" + (mounted ? "1" : "0");
}
