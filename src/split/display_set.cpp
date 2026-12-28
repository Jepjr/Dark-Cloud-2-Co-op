// display_set.cpp: display_set.hpp. Jep, 2026-12-27.
#include "coop/split/display_set.hpp"

#include <nlohmann/json.hpp>

#include "coop/split/ring.hpp"

namespace coop::split {
namespace {

using Json = nlohmann::json;

// The text's object with a "video" object in it, or null.
Json Read(std::string_view text) {
    Json root = Json::parse(text, nullptr, false);
    return root.is_object() && root.contains("video") && root["video"].is_object() ? root : Json();
}

} // namespace

std::string DisplayText(std::string_view config) {
    const Json root = Read(config);
    if (root.is_null()) {
        return "";
    }
    const Json &video = root["video"];
    Json        set = Json::object();
    for (const DisplayKey &key : kDisplayKeys) {
        if (key.shared && video.contains(key.name)) {
            set[key.name] = video[key.name];
        }
    }
    return Json{{"video", set}}.dump();
}

std::string WithDisplay(std::string_view config, std::string_view display) {
    Json       root = Read(config);
    const Json set = Read(display);
    if (root.is_null() || set.is_null()) {
        return std::string(config);
    }
    for (const DisplayKey &key : kDisplayKeys) {
        if (key.shared && set["video"].contains(key.name)) {
            root["video"][key.name] = set["video"][key.name];
        }
    }
    return root.dump();
}

std::optional<std::string> DisplayShare::Look(Ring &ring, int writer, bool first, const std::string &mine) {
    if (mine.empty()) {
        return std::nullopt;
    }
    const bool started = !held_.empty();
    if (started ? mine != held_ : first && !ring.DisplaySaid()) {
        const std::uint32_t order = ring.SayDisplay(writer, mine);
        seen_ = order != 0 ? order : seen_;
    }
    held_ = mine;
    std::string theirs;
    if (!ring.ReadDisplay(seen_, theirs) || theirs == held_) {
        return std::nullopt;
    }
    held_ = theirs;
    return theirs;
}

} // namespace coop::split
