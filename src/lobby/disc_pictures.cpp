// disc_pictures.cpp: CoopSeamDiscPicture (datapacks.cpp: a name no pack replaces), answered from disc_pictures.ipp.
// Jep, 2026-12-28; DCO2-NEW-coop-usa-pictures. Not a datapack: the Hello counts none of it, as every copy on one disc has the same.
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "coop/seam/coop_seam.hpp"
#include "coop/lobby/game_api.hpp"
#include "coop/core/log_line.hpp"

namespace {
#include "coop/lobby/disc_pictures.ipp"

struct Made {
    std::mutex                        mutex; // (textures are asked for from decode threads too)
    std::shared_ptr<const vfs::Mount> of;    // the data they were made from
    DiscPictures                      pictures;
};
// LOCAL, lifetime: process. What the data the game mounted has under another name, made at the first name asked of it.
Made g_made;
} // namespace

const std::vector<vfs::Ref> *CoopSeamDiscPicture(const std::shared_ptr<const vfs::Mount> &base, std::string_view name,
                                                 bool packed) {
    if (packed || !base) {
        return nullptr; // (a player's own pack goes first)
    }
    const std::scoped_lock lock(g_made.mutex);
    if (g_made.of != base) {
        std::vector<std::string> unmade;
        g_made.pictures = MakeDiscPictures(base, unmade);
        g_made.of = base;
        for (const std::string &target : unmade) {
            coop::LogLine("disc pictures: %s could not be made\n", target.c_str());
        }
        coop::LogLine("disc pictures: %d files taken under the port's names\n", static_cast<int>(g_made.pictures.size()));
    }
    const auto found = g_made.pictures.find(vfs::FoldKey(name));
    return found == g_made.pictures.end() ? nullptr : &found->second;
}
