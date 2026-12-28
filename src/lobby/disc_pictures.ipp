// disc_pictures.ipp: the pictures the port asks for by the European disc's names, taken from the disc's own entries under the
// names the USA disc has them (part of disc_pictures.cpp, inside its unnamed namespace). Jep, 2026-12-28; DCO2-NEW-coop-usa-pictures.
// No file of the game's is made or kept: a texture document is renamed in memory, a PNG is the disc's own entry. A line whose
// target the disc has (the European disc: all of them) or whose source it lacks does nothing. Each line was proved by comparing
// bytes against the European disc's English entry (2026-12-05): the levels are equal.
struct DiscPicture {
    const char *target; // the name the port asks for
    const char *source; // the USA disc's entry: a texture document (.json), else taken as it is
    const char *only;   // the document's entries that are this target's, " a b " (null: all of them)
};

constexpr DiscPicture kDiscPictures[] = {
    {"textures/dungeon/image/s_title/logo_d00_1.json", "textures/dungeon/image/s_title/usa/logo_d00.json", nullptr},
    {"textures/dungeon/image/s_title/logo_d01_1.json", "textures/dungeon/image/s_title/usa/logo_d01.json", nullptr},
    {"textures/dungeon/image/s_title/logo_d02_1.json", "textures/dungeon/image/s_title/usa/logo_d02.json", nullptr},
    {"textures/dungeon/image/s_title/logo_d03_1.json", "textures/dungeon/image/s_title/usa/logo_d03.json", nullptr},
    {"textures/dungeon/image/s_title/logo_d04_1.json", "textures/dungeon/image/s_title/usa/logo_d04.json", nullptr},
    {"textures/dungeon/image/s_title/logo_d05_1.json", "textures/dungeon/image/s_title/usa/logo_d05.json", nullptr},
    {"textures/dungeon/image/s_title/logo_d06_1.json", "textures/dungeon/image/s_title/usa/logo_d06.json", nullptr},
    {"textures/dungeon/image/senmetsu/finish_1.json", "textures/dungeon/image/senmetsu/usa/finish.json", nullptr},
    {"textures/dungeon/image/gameover/gameover_1.json", "textures/dungeon/image/gameover.json", nullptr},
    {"textures/dungeon/sphida/sphida_bar_1.json", "textures/dungeon/sphida/eng_sphida_bar.json", nullptr},
    {"textures/event/e00/e75/suuji_1.json", "textures/event/e00/e75/suuji.json", nullptr},
    {"textures/event/e100/e102/e102_load02_1.json", "textures/event/e100/e102/e102_load02.json", nullptr},
    {"textures/event/e700/e736/e73601_1.json", "textures/event/e700/e736/e73601.json", nullptr},
    {"textures/event/e800/e824/e82401_1.json", "textures/event/e800/e824/e82401.json", nullptr},
    {"textures/sg/gyo/grttex_new6_1.json", "textures/sg/gyo/grttex_new6.json", nullptr},
    // (the European disc splits the USA disc's one document in two)
    {"textures/event/e400/e448/e448a.json", "textures/event/e400/e448/e448.json", " e44801 e44802 e44803 e44804 "},
    {"textures/event/e400/e448/e448b.json", "textures/event/e400/e448/e448.json", " e44805 e44806 e44807 "},
    {"event/view_pal.txt", "event/view.txt", nullptr}, // the developer menu's event list
};

// The renamed texture documents: a mount that lives in memory, so they are read as any entry of the data is.
class MadeDocuments final : public vfs::Mount {
public:
    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> files;

    std::size_t Count() const override { return files.size(); }
    std::string Name(std::size_t i) const override { return files[i].first; }
    std::string Display(std::size_t i) const override { return "disc picture!" + files[i].first; }
    std::optional<std::size_t> Find(std::string_view relative) const override {
        for (std::size_t i = 0; i < files.size(); ++i) {
            if (vfs::FoldKey(files[i].first) == vfs::FoldKey(relative)) {
                return i;
            }
        }
        return std::nullopt;
    }
    std::optional<std::uint64_t> Size(std::size_t i) const override { return files[i].second.size(); }
    bool Read(std::size_t i, std::vector<std::uint8_t> &bytes, std::uint64_t max_bytes) const override {
        if (files[i].second.size() > max_bytes) {
            return false;
        }
        bytes = files[i].second;
        return true;
    }
    bool ReadInto(std::size_t i, void *buffer, std::size_t size) const override {
        if (files[i].second.size() != size) {
            return false;
        }
        std::memcpy(buffer, files[i].second.data(), size);
        return true;
    }
    std::string              Stamp(std::size_t i) const override { return Display(i); }
    std::vector<vfs::Member> List(std::string_view) const override { return {}; }
};

// Each name (folded) to its one file, as the game's datapack index holds them. Not that index's own map type: the two would
// share their template code at the link, and steplint then loses the game's writes of its memo (seen 12-28).
using DiscPictures = std::map<std::string, std::vector<vfs::Ref>>;

// What this disc's data has under another name. unmade: the lines that could not be made though the source is there.
DiscPictures MakeDiscPictures(const std::shared_ptr<const vfs::Mount> &disc, std::vector<std::string> &unmade) {
    DiscPictures made;
    const auto   documents = std::make_shared<MadeDocuments>();
    for (const DiscPicture &line : kDiscPictures) {
        const std::string target = line.target, source = line.source;
        const vfs::Ref    from = vfs::Find(disc, source);
        if (!from || vfs::Find(disc, target)) {
            continue;
        }
        if (!source.ends_with(".json")) {
            made[vfs::FoldKey(target)] = {from};
            continue;
        }
        std::vector<std::uint8_t> bytes;
        if (!vfs::Read(from, bytes)) {
            unmade.push_back(target);
            continue;
        }
        const std::string from_folder = source.substr(0, source.rfind('/') + 1);
        const std::string to_folder = target.substr(0, target.rfind('/') + 1);
        const std::string stem = target.substr(to_folder.size(), target.rfind('.') - to_folder.size());
        DiscPictures      levels;
        try {
            nlohmann::json document = nlohmann::json::parse(bytes), kept = nlohmann::json::array();
            int            k = 0;
            for (nlohmann::json &entry : document.at("entries")) {
                if (line.only && std::string_view(line.only).find(" " + entry.at("name").get<std::string>() + " ") ==
                                     std::string_view::npos) {
                    continue;
                }
                for (nlohmann::json &picture : entry.at("pictures")) {
                    for (nlohmann::json &level : picture.at("levels")) {
                        const vfs::Ref png = vfs::Find(disc, from_folder + level.get<std::string>());
                        if (!png) {
                            throw std::runtime_error("a level is missing");
                        }
                        const std::string renamed = stem + "_" + std::to_string(k++) + ".png";
                        levels[vfs::FoldKey(to_folder + renamed)] = {png};
                        level = renamed;
                    }
                }
                kept.push_back(entry);
            }
            document["entries"] = std::move(kept);
            const std::string text = document.dump();
            documents->files.emplace_back(target, std::vector<std::uint8_t>(text.begin(), text.end()));
        } catch (const std::exception &) {
            unmade.push_back(target);
            continue;
        }
        made.merge(levels);
    }
    for (std::size_t i = 0; i < documents->files.size(); ++i) {
        made[vfs::FoldKey(documents->files[i].first)] = {vfs::Ref(documents, i)};
    }
    return made;
}
