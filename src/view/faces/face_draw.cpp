// face_draw.cpp: see face_draw.hpp. The model as it stands in its idle, its square, its pixels, its ground. Jep, 2026-12-26.
#include "coop/view/faces/face_draw.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

#include <nlohmann/json.hpp>

#include "coop/view/faces/face_table.hpp"

namespace coop::faces {
namespace {

using json = nlohmann::json;
using Vec3 = std::array<double, 3>;
using Mat4 = std::array<double, 16>; // rows

constexpr int    kFiner = 3;       // each pixel is drawn as 3 by 3
constexpr double kTilt = 6.0;      // degrees
constexpr double kBelow = -60.0;   // a part wholly under this height is a second shape the game keeps out of sight
constexpr double kSquare = 98.0;   // the tables' numbers: 196ths of a square, from its corner
constexpr int    kClamp = 33071;   // glTF's CLAMP_TO_EDGE
constexpr int    kCountMost = 1 << 22; // of one list of a model's
struct Rgb {
    double r, g, b;
};
constexpr Rgb kGrounds[] = {{24, 62, 58}, {74, 30, 34}, {80, 88, 106}}; // the two of the heroes' own portraits, and a paler one for a form too dark for either

struct Stopped {};

constexpr Mat4 kOne{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Mat4 operator*(const Mat4 &a, const Mat4 &b) {
    Mat4 m{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            for (int k = 0; k < 4; ++k) {
                m[r * 4 + c] += a[r * 4 + k] * b[k * 4 + c];
            }
        }
    }
    return m;
}

Vec3 Turned(const Mat4 &m, const Vec3 &v) {
    return {m[0] * v[0] + m[1] * v[1] + m[2] * v[2], m[4] * v[0] + m[5] * v[1] + m[6] * v[2], m[8] * v[0] + m[9] * v[1] + m[10] * v[2]};
}

Vec3 Moved(const Mat4 &m, const Vec3 &v) {
    const Vec3 t = Turned(m, v);
    return {t[0] + m[3], t[1] + m[7], t[2] + m[11]};
}

// The value a share of the way up the sorted numbers, between two of them by their distance.
double Percentile(std::vector<double> &v, double percent) {
    const double      at = percent / 100.0 * static_cast<double>(v.size() - 1);
    const std::size_t low = static_cast<std::size_t>(at), high = std::min(low + 1, v.size() - 1);
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(low), v.end());
    const double a = v[low];
    const double b = high == low ? a : *std::min_element(v.begin() + static_cast<std::ptrdiff_t>(high), v.end());
    return a + (b - a) * (at - static_cast<double>(low));
}

// "../tex/stone%200.png" from a folder of the data, as a path of the data.
std::string PathOf(const std::string &folder, const std::string &uri) {
    std::string text;
    for (std::size_t i = 0; i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size()) {
            text += static_cast<char>(std::stoi(uri.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            text += uri[i];
        }
    }
    std::vector<std::string> parts;
    std::string              part;
    for (const char c : folder + "/" + text + "/") {
        if (c != '/') {
            part += c;
            continue;
        }
        if (part == "..") {
            if (parts.empty()) {
                throw std::runtime_error("a file outside the data: " + uri);
            }
            parts.pop_back();
        } else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        part.clear();
    }
    std::string path;
    for (const std::string &p : parts) {
        path += (path.empty() ? "" : "/") + p;
    }
    return path;
}

// What the game reads from a part's name after "--" (ChronicleTwo mg_dataset.cpp): light added or taken away, no light on it, not in the
// depth, turned to the camera.
struct Flags {
    enum class Blend { kNone, kAdd, kTake } blend = Blend::kNone;
    bool unlit = false, no_depth = false, faces_camera = false;
};
Flags FlagsOf(std::string name) {
    name = name.substr(0, name.find('.'));
    const std::size_t at = name.find("--");
    std::string       s = at == std::string::npos ? "" : name.substr(at + 2);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    const auto has = [&](const char *word) { return s.find(word) != std::string::npos; };
    return {has("APP") ? Flags::Blend::kAdd : has("ANN") ? Flags::Blend::kTake : Flags::Blend::kNone, has("C0"), has("Z0"), has("BA") || has("BY")};
}

// A joint a head hangs on, by its name; never a hit shape or a drawn part.
bool NamesHead(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto has = [&](const char *word) { return name.find(word) != std::string::npos; };
    return (has("head") || has("atama") || has("kao") || has("face")) && !has("col_") && !has("--");
}

struct Corner {
    Vec3                  at{}, normal{};
    std::array<double, 2> uv{};
    std::array<double, 4> colour{1, 1, 1, 1};
};
struct Part {
    std::string         name;
    Flags               flags;
    int                 material = -1;
    bool                normals = false;
    std::vector<Corner> corners; // three a triangle
    std::vector<bool>   head;    // by corner: it moves with the head
};

struct Numbers {
    int                 each = 1, count = 0;
    std::vector<double> v;
    const double       *row(std::size_t i) const {
        return v.data() + i * static_cast<std::size_t>(each);
    }
};

class Model {
public:
    Model(const Source &source, std::string_view name) : source_(source), folder_("dungeon/monster") {
        const std::string stem = folder_ + "/" + std::string(name);
        gltf_ = json::parse(Read(stem + ".gltf"));
        game_ = json::parse(Read(stem + ".game.json"));
        std::vector<std::uint8_t> bytes;
        if (source_.read(stem + ".character.json", bytes) || source_.read("gameplay/" + stem + ".character.json", bytes)) {
            character_ = nlohmann::ordered_json::parse(bytes);
        }
        for (const json &buffer : gltf_.value("buffers", json::array())) {
            buffers_.push_back(Read(PathOf(folder_, buffer.at("uri").get<std::string>())));
        }
    }

    // The scene of the profile's model, and its idle's clip (none: the pose the model was made in).
    void Choose() {
        std::size_t                  index = 0;
        const nlohmann::ordered_json profiles = character_.value("profiles", nlohmann::ordered_json::object());
        auto                         profile = profiles.end();
        if (const auto main = character_.find("default_profile"); main != character_.end() && main->is_string()) {
            profile = profiles.find(main->get<std::string>());
        }
        profile = profile == profiles.end() ? profiles.begin() : profile;
        if (profile != profiles.end()) {
            bool found = false;
            for (const auto &command : profile->value("commands", nlohmann::ordered_json::array())) {
                for (const auto &arg : command.at("command") == "MODEL" ? command.at("args") : nlohmann::ordered_json::array()) {
                    if (!found && arg.is_object() && arg.value("kind", "") == "model" && arg.contains("index") && arg["index"].is_number_integer()) {
                        index = arg["index"].get<std::size_t>();
                        found = true;
                    }
                }
            }
        }
        scene_ = game_.at("models").at(index).value("scene", index);
        std::string chosen;
        for (const json &resource : Animations()) {
            for (const json &variant : resource.value("variants", json::array())) {
                if (variant.value("model", -1) != static_cast<int>(index)) {
                    continue;
                }
                for (std::size_t k = 0; k < resource.at("actions").size(); ++k) {
                    const json       &clip = variant.at("animations").at(k);
                    const std::string name = resource["actions"][k].at("name").get<std::string>();
                    if (!clip.is_null() && (!clip_ || (name == "idle" && chosen != "idle"))) {
                        clip_ = clip.get<std::size_t>();
                        chosen = name;
                    }
                }
            }
        }
    }

    // Another action than the idle, from the same set.
    void ChooseAction(const std::string &name) {
        for (const json &resource : Animations()) {
            for (const json &variant : resource.value("variants", json::array())) {
                const json &clips = variant.at("animations");
                if (!clip_ || std::none_of(clips.begin(), clips.end(), [&](const json &clip) { return clip == *clip_; })) {
                    continue;
                }
                for (std::size_t k = 0; k < resource.at("actions").size(); ++k) {
                    if (resource["actions"][k].at("name") == name && !clips.at(k).is_null()) {
                        clip_ = clips[k].get<std::size_t>();
                        return;
                    }
                }
            }
        }
        throw std::runtime_error("no action " + name);
    }

    std::vector<Part> Parts(double moment) {
        const json &nodes = gltf_.at("nodes");
        Pose(moment);
        world_.assign(nodes.size(), std::nullopt);
        order_.clear();
        for (const json &root : gltf_.at("scenes").at(scene_).at("nodes")) {
            Walk(root.get<std::size_t>(), kOne);
        }
        std::vector<bool> heads(nodes.size());
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (NamesHead(nodes[i].value("name", ""))) {
                MarkHead(i, heads);
            }
        }
        std::vector<Part> parts;
        for (const std::size_t i : order_) {
            if (!nodes[i].contains("mesh")) {
                continue;
            }
            const json               &mesh = gltf_.at("meshes").at(nodes[i]["mesh"].get<std::size_t>());
            const std::vector<double> weights = !weights_[i].empty() ? weights_[i] : mesh.value("weights", std::vector<double>());
            for (const json &primitive : mesh.at("primitives")) {
                if (source_.stop && source_.stop()) {
                    throw Stopped{};
                }
                Part part = PartOf(i, primitive, weights, heads);
                if (!part.corners.empty()) {
                    parts.push_back(std::move(part));
                }
            }
        }
        return parts;
    }

    json Material(int index) const {
        return index < 0 ? json::object() : gltf_.at("materials").at(static_cast<std::size_t>(index));
    }
    bool Textured(int index) const {
        const json material = Material(index);
        return material.contains("pbrMetallicRoughness") && material["pbrMetallicRoughness"].contains("baseColorTexture");
    }
    const Image &Picture(std::size_t texture) {
        const std::size_t image = gltf_.at("textures").at(texture).at("source").get<std::size_t>();
        const auto [at, fresh] = images_.try_emplace(image);
        if (fresh) {
            const std::string path = PathOf(folder_, gltf_.at("images").at(image).at("uri").get<std::string>());
            if (!source_.picture(Read(path), at->second) || at->second.width == 0 || at->second.height == 0) {
                throw std::runtime_error("a picture that cannot be read: " + path);
            }
        }
        return at->second;
    }
    std::pair<bool, bool> Clamps(std::size_t texture) const {
        const json &row = gltf_.at("textures").at(texture);
        const json  sampler = row.contains("sampler") ? gltf_.at("samplers").at(row["sampler"].get<std::size_t>()) : json::object();
        return {sampler.value("wrapS", 0) == kClamp, sampler.value("wrapT", 0) == kClamp};
    }

private:
    std::vector<std::uint8_t> Read(const std::string &path) const {
        std::vector<std::uint8_t> bytes;
        if (!source_.read(path, bytes)) {
            throw std::runtime_error("not in the data: " + path);
        }
        return bytes;
    }

    json Animations() const {
        return game_.value("resources", json::object()).value("animations", json::array());
    }

    double One(const std::vector<std::uint8_t> &bytes, std::size_t at, int type) const {
        const auto read = [&]<class T>(T value) {
            if (at + sizeof value > bytes.size()) {
                throw std::runtime_error("a model's buffer is too short");
            }
            std::memcpy(&value, bytes.data() + at, sizeof value);
            return static_cast<double>(value);
        };
        switch (type) {
            case 5120: return read(std::int8_t{});
            case 5121: return read(std::uint8_t{});
            case 5122: return read(std::int16_t{});
            case 5123: return read(std::uint16_t{});
            case 5125: return read(std::uint32_t{});
            case 5126: return read(float{});
            default: throw std::runtime_error("a number of an unknown type in the model");
        }
    }

    static std::size_t SizeOf(int type) {
        return type == 5120 || type == 5121 ? 1 : type == 5122 || type == 5123 ? 2 : 4;
    }

    void ReadView(const json &from, std::size_t view_no, int type, int each, std::size_t count, std::vector<double> &to) const {
        const json                      &view = gltf_.at("bufferViews").at(view_no);
        const std::vector<std::uint8_t> &bytes = buffers_.at(view.at("buffer").get<std::size_t>());
        const std::size_t size = SizeOf(type), stride = std::max<std::size_t>(view.value("byteStride", std::size_t{0}), 0);
        const std::size_t step = stride != 0 ? stride : size * static_cast<std::size_t>(each);
        const std::size_t start = view.value("byteOffset", std::size_t{0}) + from.value("byteOffset", std::size_t{0});
        if (count > bytes.size()) {
            throw std::runtime_error("a model's buffer is too short");
        }
        to.resize(count * static_cast<std::size_t>(each));
        for (std::size_t i = 0; i < count; ++i) {
            for (int c = 0; c < each; ++c) {
                to[i * static_cast<std::size_t>(each) + static_cast<std::size_t>(c)] = One(bytes, start + i * step + static_cast<std::size_t>(c) * size, type);
            }
        }
    }

    Numbers Accessor(std::size_t index) const {
        static const std::map<std::string, int> kEach{{"SCALAR", 1}, {"VEC2", 2}, {"VEC3", 3}, {"VEC4", 4}, {"MAT4", 16}};
        const json                             &row = gltf_.at("accessors").at(index);
        const int                               type = row.at("componentType").get<int>();
        Numbers                                 out;
        out.each = kEach.at(row.at("type").get<std::string>());
        out.count = row.at("count").get<int>();
        if (out.count < 0 || out.count > kCountMost) {
            throw std::runtime_error("a model of too many numbers");
        }
        const std::size_t count = static_cast<std::size_t>(out.count), each = static_cast<std::size_t>(out.each);
        if (row.contains("bufferView")) {
            ReadView(row, row["bufferView"].get<std::size_t>(), type, out.each, count, out.v);
        } else {
            out.v.assign(count * each, 0.0);
        }
        if (const auto sparse = row.find("sparse"); sparse != row.end()) {
            const std::size_t   some = sparse->at("count").get<std::size_t>();
            const json         &places = sparse->at("indices"), &values = sparse->at("values");
            std::vector<double> place, value;
            ReadView(places, places.at("bufferView").get<std::size_t>(), places.at("componentType").get<int>(), 1, some, place);
            ReadView(values, values.at("bufferView").get<std::size_t>(), type, out.each, some, value);
            for (std::size_t i = 0; i < some; ++i) {
                for (std::size_t c = 0; c < each; ++c) {
                    out.v.at(static_cast<std::size_t>(place[i]) * each + c) = value[i * each + c];
                }
            }
        }
        if (row.value("normalized", false) && type != 5126) {
            const double most = type == 5120 ? 127.0 : type == 5121 ? 255.0 : type == 5122 ? 32767.0 : type == 5123 ? 65535.0 : 4294967295.0;
            for (double &v : out.v) {
                v /= most;
            }
        }
        return out;
    }

    // Every node's own place at that moment of the clip.
    void Pose(double moment) {
        struct Place {
            Vec3                  t{0, 0, 0}, s{1, 1, 1};
            std::array<double, 4> r{0, 0, 0, 1};
            std::optional<Mat4>   whole;
        };
        const json        &nodes = gltf_.at("nodes");
        std::vector<Place> places(nodes.size());
        weights_.assign(nodes.size(), {});
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            places[i].t = nodes[i].value("translation", places[i].t);
            places[i].r = nodes[i].value("rotation", places[i].r);
            places[i].s = nodes[i].value("scale", places[i].s);
            if (nodes[i].contains("matrix")) {
                const Mat4 columns = nodes[i]["matrix"].get<Mat4>();
                Mat4       rows{};
                for (std::size_t k = 0; k < 16; ++k) {
                    rows[k / 4 + k % 4 * 4] = columns[k];
                }
                places[i].whole = rows;
            }
        }
        if (clip_) {
            const json &clip = gltf_.at("animations").at(*clip_);
            double      end = 0.0;
            for (const json &sampler : clip.at("samplers")) {
                const Numbers times = Accessor(sampler.at("input").get<std::size_t>());
                end = times.v.empty() ? end : std::max(end, *std::max_element(times.v.begin(), times.v.end()));
            }
            for (const json &channel : clip.at("channels")) {
                const json &target = channel.at("target");
                if (!target.contains("node")) {
                    continue;
                }
                const json         &sampler = clip["samplers"].at(channel.at("sampler").get<std::size_t>());
                const std::string   way = sampler.value("interpolation", "LINEAR"), path = target.at("path").get<std::string>();
                const std::size_t   node = target["node"].get<std::size_t>();
                std::vector<double> now = At(Accessor(sampler.at("input").get<std::size_t>()), Accessor(sampler.at("output").get<std::size_t>()), way,
                                             end * moment, path == "rotation");
                Place &place = places.at(node);
                place.whole.reset();
                if (path == "rotation" && now.size() == 4) {
                    std::copy(now.begin(), now.end(), place.r.begin());
                } else if ((path == "translation" || path == "scale") && now.size() == 3) {
                    std::copy(now.begin(), now.end(), (path == "scale" ? place.s : place.t).begin());
                } else if (path == "weights") {
                    weights_.at(node) = std::move(now);
                }
            }
        }
        local_.clear();
        for (const Place &p : places) {
            const auto [x, y, z, w] = p.r;
            local_.push_back(p.whole.value_or(Mat4{(1 - 2 * (y * y + z * z)) * p.s[0], 2 * (x * y - z * w) * p.s[1], 2 * (x * z + y * w) * p.s[2], p.t[0],
                                                   2 * (x * y + z * w) * p.s[0], (1 - 2 * (x * x + z * z)) * p.s[1], 2 * (y * z - x * w) * p.s[2], p.t[1],
                                                   2 * (x * z - y * w) * p.s[0], 2 * (y * z + x * w) * p.s[1], (1 - 2 * (x * x + y * y)) * p.s[2], p.t[2],
                                                   0, 0, 0, 1}));
        }
    }

    // A channel's value at a time, between the two keys round it (a cubic one's keys alone: this is one still picture).
    static std::vector<double> At(const Numbers &times, const Numbers &values, const std::string &way, double time, bool rotation) {
        const std::size_t keys = times.v.size(), cubic = way == "CUBICSPLINE" ? 3 : 1;
        if (keys == 0 || values.v.size() % (keys * cubic) != 0) {
            throw std::runtime_error("a clip whose keys and values do not match");
        }
        const std::size_t each = values.v.size() / keys / cubic;
        const std::size_t after = static_cast<std::size_t>(std::upper_bound(times.v.begin(), times.v.end(), time) - times.v.begin());
        const std::size_t j = after == 0 ? 0 : after - 1, next = std::min(j + 1, keys - 1);
        const double      f = way == "STEP" || next == j ? 0.0 : std::clamp((time - times.v[j]) / (times.v[next] - times.v[j]), 0.0, 1.0);
        const double     *a = values.v.data() + (j * cubic + cubic / 2) * each, *b = values.v.data() + (next * cubic + cubic / 2) * each;
        double            dot = 0.0, length = 0.0;
        for (std::size_t c = 0; c < each; ++c) {
            dot += a[c] * b[c];
        }
        const double        sign = rotation && dot < 0 ? -1.0 : 1.0; // (a turn the short way round)
        std::vector<double> now(each);
        for (std::size_t c = 0; c < each; ++c) {
            now[c] = a[c] + (sign * b[c] - a[c]) * f;
            length += now[c] * now[c];
        }
        if (rotation && length > 0) {
            for (double &v : now) {
                v /= std::sqrt(length);
            }
        }
        return now;
    }

    void Walk(std::size_t i, const Mat4 &above) {
        const json &node = gltf_.at("nodes").at(i);
        const json  seen = node.value("extensions", json::object()).value("KHR_node_visibility", json::object());
        if (!seen.value("visible", true) || world_[i]) {
            return;
        }
        world_[i] = above * local_[i];
        order_.push_back(i);
        for (const json &child : node.value("children", json::array())) {
            Walk(child.get<std::size_t>(), *world_[i]);
        }
    }

    void MarkHead(std::size_t i, std::vector<bool> &heads) const {
        if (heads.at(i)) {
            return;
        }
        heads[i] = true;
        for (const json &child : gltf_["nodes"][i].value("children", json::array())) {
            MarkHead(child.get<std::size_t>(), heads);
        }
    }

    Part PartOf(std::size_t node_no, const json &primitive, const std::vector<double> &weights, const std::vector<bool> &heads) const {
        const json  &node = gltf_["nodes"][node_no];
        const json  &has = primitive.at("attributes");
        const int    corners = gltf_.at("accessors").at(has.at("POSITION").get<std::size_t>()).at("count").get<int>();
        const auto   take = [&](const std::string &name, int least) { // (one row a corner, each of so many numbers)
            Numbers row = Accessor(has.at(name).get<std::size_t>());
            if (row.count != corners || row.each < least) {
                throw std::runtime_error("a part whose lists do not match: " + name);
            }
            return row;
        };
        Numbers      at = take("POSITION", 3), normal = has.contains("NORMAL") ? take("NORMAL", 3) : Numbers{};
        const auto   count = static_cast<std::size_t>(at.count);
        const json   targets = primitive.value("targets", json::array());
        for (std::size_t k = 0; k < std::min(weights.size(), targets.size()); ++k) {
            for (const auto &[name, to] : std::array<std::pair<const char *, Numbers *>, 2>{{{"POSITION", &at}, {"NORMAL", &normal}}}) {
                if (weights[k] != 0.0 && targets[k].contains(name) && !to->v.empty()) {
                    const Numbers by = Accessor(targets[k][name].get<std::size_t>());
                    for (std::size_t c = 0; c < std::min(by.v.size(), to->v.size()); ++c) {
                        to->v[c] += weights[k] * by.v[c];
                    }
                }
            }
        }
        std::vector<Mat4>   places(count, *world_[node_no]);
        std::vector<double> headed(count, heads[node_no] ? 1.0 : 0.0);
        if (node.contains("skin") && has.contains("JOINTS_0")) {
            const json       &skin = gltf_.at("skins").at(node["skin"].get<std::size_t>());
            const auto        joints = skin.at("joints").get<std::vector<std::size_t>>();
            const Numbers     bind = skin.contains("inverseBindMatrices") ? Accessor(skin["inverseBindMatrices"].get<std::size_t>()) : Numbers{};
            std::vector<Mat4> bones;
            for (std::size_t j = 0; j < joints.size(); ++j) {
                Mat4 back = kOne;
                for (std::size_t k = 0; !bind.v.empty() && k < 16; ++k) {
                    back[k / 4 + k % 4 * 4] = bind.v.at(j * 16 + k);
                }
                bones.push_back(world_.at(joints[j]).value_or(kOne) * back);
            }
            std::vector<double> total(count, 0.0);
            places.assign(count, Mat4{});
            headed.assign(count, 0.0);
            for (int g = 0; has.contains("JOINTS_" + std::to_string(g)); ++g) {
                const Numbers which = take("JOINTS_" + std::to_string(g), 4), much = take("WEIGHTS_" + std::to_string(g), 4);
                for (std::size_t i = 0; i < count * 4; ++i) {
                    const double weight = much.v.at(i);
                    if (weight == 0.0) {
                        continue;
                    }
                    const auto  joint = static_cast<std::size_t>(which.v.at(i));
                    const Mat4 &bone = bones.at(joint);
                    for (std::size_t k = 0; k < 16; ++k) {
                        places[i / 4][k] += bone[k] * weight;
                    }
                    total[i / 4] += weight;
                    headed[i / 4] += heads[joints[joint]] ? weight : 0.0;
                }
            }
            for (std::size_t i = 0; i < count; ++i) {
                for (double &v : places[i]) {
                    v /= total[i] > 0 ? total[i] : 1.0;
                }
            }
        }
        const Numbers       uv = has.contains("TEXCOORD_0") ? take("TEXCOORD_0", 2) : Numbers{};
        const Numbers       colour = has.contains("COLOR_0") ? take("COLOR_0", 3) : Numbers{};
        std::vector<Corner> all(count);
        for (std::size_t i = 0; i < count; ++i) {
            all[i].at = Moved(places[i], {at.row(i)[0], at.row(i)[1], at.row(i)[2]});
            if (!normal.v.empty()) {
                all[i].normal = Turned(places[i], {normal.row(i)[0], normal.row(i)[1], normal.row(i)[2]});
            }
            if (!uv.v.empty()) {
                all[i].uv = {uv.row(i)[0], uv.row(i)[1]};
            }
            for (int c = 0; !colour.v.empty() && c < std::min(colour.each, 4); ++c) {
                all[i].colour[static_cast<std::size_t>(c)] = colour.row(i)[c];
            }
        }
        std::vector<std::size_t> order;
        if (primitive.contains("indices")) {
            const Numbers index = Accessor(primitive["indices"].get<std::size_t>());
            order.assign(index.v.begin(), index.v.end());
        } else {
            for (std::size_t i = 0; i < count; ++i) {
                order.push_back(i);
            }
        }
        Part part{node.value("name", std::to_string(node_no)), {}, primitive.value("material", -1), !normal.v.empty(), {}, {}};
        part.flags = FlagsOf(part.name);
        const auto corner = [&](std::size_t k) {
            part.corners.push_back(all.at(order[k]));
            part.head.push_back(headed[order[k]] > 0.5);
        };
        const int mode = primitive.value("mode", 4);
        for (std::size_t k = 0; (mode == 4 || mode == 5 || mode == 6) && k + 2 < order.size(); k += mode == 4 ? 3 : 1) {
            const bool odd = mode == 5 && k % 2 == 1;
            corner(mode == 6 ? 0 : odd ? k + 1 : k);
            corner(mode == 6 ? k + 1 : odd ? k : k + 1);
            corner(k + 2);
        }
        return part;
    }

    const Source                          &source_;
    std::string                            folder_;
    json                                   gltf_, game_;
    nlohmann::ordered_json                 character_ = nlohmann::ordered_json::object();
    std::vector<std::vector<std::uint8_t>> buffers_;
    std::map<std::size_t, Image>           images_;
    std::size_t                            scene_ = 0;
    std::optional<std::size_t>             clip_;
    std::vector<Mat4>                      local_;
    std::vector<std::optional<Mat4>>       world_;
    std::vector<std::vector<double>>       weights_;
    std::vector<std::size_t>               order_;
};

// A square of what the camera sees: its middle and its half side.
struct Square {
    double x = 0.0, y = 0.0, half = 0.0;
};

struct Reach {
    double x0 = std::numeric_limits<double>::max(), y0 = x0, x1 = std::numeric_limits<double>::lowest(), y1 = x1;
    void   Add(const Vec3 &at) {
        x0 = std::min(x0, at[0]), x1 = std::max(x1, at[0]);
        y0 = std::min(y0, at[1]), y1 = std::max(y1, at[1]);
    }
    Square Whole() const {
        return {(x0 + x1) / 2, (y0 + y1) / 2, std::max(x1 - x0, y1 - y0) / 2 * 1.04};
    }
};

// A share of the points left out at each end, for a square no stray corner sets.
Reach Between(const std::vector<Vec3> &points, double low, double high) {
    std::vector<double> x, y;
    for (const Vec3 &pt : points) {
        x.push_back(pt[0]);
        y.push_back(pt[1]);
    }
    Reach r;
    r.x0 = Percentile(x, low), r.x1 = Percentile(x, high), r.y0 = Percentile(y, low), r.y1 = Percentile(y, high);
    return r;
}

Mat4 Camera(double turn) {
    const double y = turn * std::numbers::pi / 180.0, pt = kTilt * std::numbers::pi / 180.0;
    const Mat4   round{std::cos(y), 0, std::sin(y), 0, 0, 1, 0, 0, -std::sin(y), 0, std::cos(y), 0, 0, 0, 0, 1};
    const Mat4   tilt{1, 0, 0, 0, 0, std::cos(pt), -std::sin(pt), 0, 0, std::sin(pt), std::cos(pt), 0, 0, 0, 0, 1};
    return tilt * round;
}

const FormCrop *FormCropOf(std::string_view model) {
    const auto *at = std::find_if(std::begin(kFormCrops), std::end(kFormCrops), [&](const FormCrop &row) { return row.model == model; });
    return at != std::end(kFormCrops) ? at : nullptr;
}

const HandCrop *HandCropOf(std::string_view model) {
    const auto find = [](std::string_view name) {
        const auto *at = std::find_if(std::begin(kHandCrops), std::end(kHandCrops), [&](const HandCrop &row) { return row.model == name; });
        return at != std::end(kHandCrops) ? at : nullptr;
    };
    const HandCrop *row = find(model);
    return row == nullptr && !model.empty() && model.back() >= 'a' && model.back() <= 'z' ? find(model.substr(0, model.size() - 1)) : row;
}

// The parts drawn on a square of side by side finer pixels, nearest first; what is half seen through after them, from the back.
class Canvas {
public:
    Canvas(Model &model, const Source &source, int side, const Square &square)
        : model_(model), source_(source), side_(side), square_(square), scale_(side / 2.0 / square.half), pixels_(static_cast<std::size_t>(side) * static_cast<std::size_t>(side)) {}

    void Draw(const std::vector<Part> &parts) {
        std::vector<Look> looks;
        looks.reserve(parts.size());
        for (const Part &part : parts) {
            looks.push_back(LookOf(part));
        }
        struct Later {
            double      depth;
            const Look *look;
            std::size_t first;
        };
        std::vector<Later> later;
        for (const Look &look : looks) {
            for (std::size_t i = 0; i + 2 < look.part->corners.size(); i += 3) {
                if (i % 768 == 0 && source_.stop && source_.stop()) {
                    throw Stopped{};
                }
                if (Triangle(look, i, false)) {
                    const std::vector<Corner> &c = look.part->corners;
                    later.push_back({(c[i].at[2] + c[i + 1].at[2] + c[i + 2].at[2]) / 3.0, &look, i});
                }
            }
        }
        std::stable_sort(later.begin(), later.end(), [](const Later &a, const Later &b) { return a.depth < b.depth; });
        for (const Later &one : later) {
            Triangle(*one.look, one.first, true);
        }
    }

    // Each picture's pixel from its finer ones: colour 0 to 1 and how much of it is covered.
    std::vector<std::array<double, 4>> Picture() const {
        const int                          side = side_ / kFiner;
        std::vector<std::array<double, 4>> out(static_cast<std::size_t>(side) * static_cast<std::size_t>(side));
        for (int y = 0; y < side_; ++y) {
            for (int x = 0; x < side_; ++x) {
                const Pixel &p = pixels_[static_cast<std::size_t>(y * side_ + x)];
                auto        &to = out[static_cast<std::size_t>(y / kFiner * side + x / kFiner)];
                for (std::size_t c = 0; c < 3; ++c) {
                    to[c] += p.rgb[c] * p.cover;
                }
                to[3] += p.cover;
            }
        }
        for (auto &to : out) {
            for (std::size_t c = 0; c < 3; ++c) {
                to[c] = std::clamp(to[c] / std::max(to[3], 1e-6), 0.0, 1.0);
            }
            to[3] = std::clamp(to[3] / (kFiner * kFiner), 0.0, 1.0);
        }
        return out;
    }

private:
    struct Pixel {
        Vec3   rgb{};
        double cover = 0.0, depth = -1e18;
    };
    struct Look {
        const Part           *part = nullptr;
        const Image          *texture = nullptr;
        std::pair<bool, bool> clamps;
        std::array<double, 4> factor{1, 1, 1, 1};
    };

    Look LookOf(const Part &part) {
        Look       look{&part, nullptr, {}, {1, 1, 1, 1}};
        const json surface = model_.Material(part.material).value("pbrMetallicRoughness", json::object());
        look.factor = surface.value("baseColorFactor", look.factor);
        if (const auto texture = surface.find("baseColorTexture"); texture != surface.end()) {
            const std::size_t index = texture->at("index").get<std::size_t>();
            look.texture = &model_.Picture(index);
            look.clamps = model_.Clamps(index);
        }
        return look;
    }

    static std::array<double, 4> Texel(const Look &look, double u, double v) {
        const Image &image = *look.texture;
        const auto   place = [](double at, int size, bool clamps) {
            const double low = std::floor(at);
            const auto   in = [&](double i) {
                return clamps ? static_cast<int>(std::clamp(i, 0.0, size - 1.0)) : static_cast<int>(i - std::floor(i / size) * size) % size;
            };
            return std::tuple{in(low), in(low + 1), at - low};
        };
        const auto [x0, x1, fx] = place(u * image.width - 0.5, static_cast<int>(image.width), look.clamps.first);
        const auto [y0, y1, fy] = place(v * image.height - 0.5, static_cast<int>(image.height), look.clamps.second);
        std::array<double, 4> sum{};
        for (const auto &[x, y, share] : std::array<std::tuple<int, int, double>, 4>{
                 {{x0, y0, (1 - fx) * (1 - fy)}, {x1, y0, fx * (1 - fy)}, {x0, y1, (1 - fx) * fy}, {x1, y1, fx * fy}}}) {
            const std::uint8_t *texel = image.rgba.data() + (static_cast<std::size_t>(y) * image.width + static_cast<std::size_t>(x)) * 4;
            for (std::size_t c = 0; c < 4; ++c) {
                sum[c] += texel[c] / 255.0 * share;
            }
        }
        return sum;
    }

    // Draws what of the triangle is whole (after: what is half seen through). Answers whether there is something for after.
    bool Triangle(const Look &look, std::size_t first, bool after) {
        const Part   &part = *look.part;
        const Corner *c = part.corners.data() + first;
        const double  mid = side_ / 2.0;
        double        x[3], y[3];
        for (int i = 0; i < 3; ++i) {
            x[i] = (c[i].at[0] - square_.x) * scale_ + mid;
            y[i] = mid - (c[i].at[1] - square_.y) * scale_;
        }
        const double area = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2]);
        const auto   edge = [&](double v) { return static_cast<int>(std::clamp(v, -1.0, side_ + 1.0)); };
        const int    x0 = std::max(0, edge(std::floor(std::min({x[0], x[1], x[2]})))), x1 = std::min(side_ - 1, edge(std::ceil(std::max({x[0], x[1], x[2]}))));
        const int    y0 = std::max(0, edge(std::floor(std::min({y[0], y[1], y[2]})))), y1 = std::min(side_ - 1, edge(std::ceil(std::max({y[0], y[1], y[2]}))));
        if (!(std::abs(area) >= 1e-9)) {
            return false;
        }
        static constexpr Vec3 kLight{-0.349430, 0.549105, 0.758763}; // (-0.35, 0.55, 0.76), one long: the upper left, in front
        bool                  rest = false;
        for (int py = y0; py <= y1; ++py) {
            for (int px = x0; px <= x1; ++px) {
                const double gx = px + 0.5, gy = py + 0.5;
                const double a = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / area;
                const double b = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / area;
                const double w[3] = {a, b, 1 - a - b};
                if (w[0] < -1e-6 || w[1] < -1e-6 || w[2] < -1e-6) {
                    continue;
                }
                Pixel       &pixel = pixels_[static_cast<std::size_t>(py * side_ + px)];
                const double depth = w[0] * c[0].at[2] + w[1] * c[1].at[2] + w[2] * c[2].at[2];
                if (!(depth > pixel.depth)) {
                    continue;
                }
                if (part.flags.blend != Flags::Blend::kNone && !after) {
                    return true;
                }
                const auto            mix = [&](auto field, std::size_t k) { return w[0] * (c[0].*field)[k] + w[1] * (c[1].*field)[k] + w[2] * (c[2].*field)[k]; };
                std::array<double, 4> colour;
                for (std::size_t k = 0; k < 4; ++k) {
                    colour[k] = mix(&Corner::colour, k) * look.factor[k];
                }
                if (look.texture != nullptr) {
                    const std::array<double, 4> texel = Texel(look, mix(&Corner::uv, 0), mix(&Corner::uv, 1));
                    for (std::size_t k = 0; k < 4; ++k) {
                        colour[k] *= texel[k];
                    }
                }
                double shade = 1.0;
                if (part.normals && !part.flags.unlit) {
                    const Vec3   n{mix(&Corner::normal, 0), mix(&Corner::normal, 1), mix(&Corner::normal, 2)};
                    const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-9;
                    shade = 0.78 + 0.42 * std::clamp((n[0] * kLight[0] + n[1] * kLight[1] + n[2] * kLight[2]) / length, 0.0, 1.0);
                }
                Vec3 rgb;
                for (std::size_t k = 0; k < 3; ++k) {
                    rgb[k] = std::clamp(colour[k] * shade, 0.0, 1.0);
                }
                rest = Put(pixel, part.flags, rgb, std::clamp(colour[3], 0.0, 1.0), depth, after) || rest;
            }
        }
        return rest;
    }

    static bool Put(Pixel &pixel, const Flags &flags, const Vec3 &rgb, double cover, double depth, bool after) {
        if (flags.blend != Flags::Blend::kNone) { // (over nothing it shows as itself)
            const double sign = flags.blend == Flags::Blend::kAdd ? cover : -cover;
            const double most = std::max({rgb[0], rgb[1], rgb[2]}) * cover, now = pixel.cover + (1 - pixel.cover) * most;
            for (std::size_t k = 0; k < 3; ++k) {
                pixel.rgb[k] = std::clamp(std::clamp(pixel.rgb[k] * pixel.cover + rgb[k] * sign, 0.0, 1.0) / std::max(now, 1e-6), 0.0, 1.0);
            }
            pixel.cover = now;
            return false;
        }
        if (cover > 0.9) {
            if (!after) {
                pixel.rgb = rgb;
                pixel.cover = 1.0;
                pixel.depth = flags.no_depth ? pixel.depth : depth;
            }
            return false;
        }
        if (cover <= 0.03 || !after) {
            return cover > 0.03;
        }
        const double now = cover + pixel.cover * (1 - cover);
        for (std::size_t k = 0; k < 3; ++k) {
            pixel.rgb[k] = (rgb[k] * cover + pixel.rgb[k] * pixel.cover * (1 - cover)) / now;
        }
        pixel.cover = now;
        return false;
    }

    Model             &model_;
    const Source      &source_;
    int                side_;
    Square             square_;
    double             scale_;
    std::vector<Pixel> pixels_;
};

// A dark one a little lighter, then the ground it stands out from best, lighter at the upper left.
Image Finished(std::vector<std::array<double, 4>> picture, int side) {
    std::vector<double> bright;
    for (const auto &at_pixel : picture) {
        if (at_pixel[3] > 0.5) {
            bright.push_back(std::max({at_pixel[0], at_pixel[1], at_pixel[2]}));
        }
    }
    if (bright.empty()) {
        throw std::runtime_error("nothing visible");
    }
    const double mid = std::clamp(Percentile(bright, 50), 1e-6, 1.0 - 1e-6), power = std::clamp(std::log(0.5) / std::log(mid), 0.78, 1.0);
    for (auto &at_pixel : picture) {
        for (std::size_t c = 0; c < 3; ++c) {
            at_pixel[c] = std::pow(at_pixel[c], power);
        }
    }
    const Rgb *ground = nullptr;
    double     farthest = -1.0;
    for (const Rgb &one : kGrounds) {
        std::vector<double> away;
        for (const auto &at_pixel : picture) {
            if (at_pixel[3] > 0.5) {
                away.push_back(std::hypot(at_pixel[0] * 255 - one.r, at_pixel[1] * 255 - one.g, at_pixel[2] * 255 - one.b));
            }
        }
        if (const double near = Percentile(away, 25); near > farthest) {
            farthest = near;
            ground = &one;
        }
    }
    Image image{static_cast<std::uint32_t>(side), static_cast<std::uint32_t>(side), {}};
    image.rgba.reserve(picture.size() * 4);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const double fall = 1.25 - 0.6 * std::clamp(std::hypot(x * 2.0 / (side - 1) - 1 + 0.2, y * 2.0 / (side - 1) - 1 + 0.35), 0.0, 1.4);
            const auto  &at_pixel = picture[static_cast<std::size_t>(y * side + x)];
            const double under[3] = {ground->r * fall, ground->g * fall, ground->b * fall};
            for (std::size_t c = 0; c < 3; ++c) {
                image.rgba.push_back(static_cast<std::uint8_t>(std::lround(at_pixel[c] * 255 * at_pixel[3] + std::min(under[c], 255.0) * (1 - at_pixel[3]))));
            }
            image.rgba.push_back(255);
        }
    }
    return image;
}

std::vector<Vec3> Points(const std::vector<Part> &parts) {
    std::vector<Vec3> points;
    for (const Part &part : parts) {
        for (const Corner &corner : part.corners) {
            points.push_back(corner.at);
        }
    }
    return points;
}

Reach ReachOf(const std::vector<Vec3> &points) {
    Reach reach;
    for (const Vec3 &p : points) {
        reach.Add(p);
    }
    return reach;
}

void See(std::vector<Part> &parts, const Mat4 &camera) {
    for (Part &part : parts) {
        for (Corner &corner : part.corners) {
            corner.at = Turned(camera, corner.at);
            corner.normal = Turned(camera, corner.normal);
        }
    }
}

// The approved forms: the head's square on the front view, then the face's by where most of what lies in it is on the turned view.
Square FormSquare(const FormCrop &crop, std::vector<Part> &parts) {
    const std::vector<Vec3> front = Points(parts);
    const Reach             all = ReachOf(front);
    const Square            whole = all.Whole();
    const double            half = crop.half * whole.half / kSquare;
    const double            x = whole.x + (crop.x - kSquare) * whole.half / kSquare, y = whole.y - (crop.y - kSquare) * whole.half / kSquare;
    See(parts, Camera(25.0));
    const std::vector<Vec3> turned = Points(parts);
    std::vector<Vec3>       near;
    for (std::size_t i = 0; i < front.size(); ++i) {
        if (std::abs(front[i][0] - x) < half && std::abs(front[i][1] - y) < half) {
            near.push_back(turned[i]);
        }
    }
    if (near.empty()) {
        throw std::runtime_error("nothing where its face should be");
    }
    const Reach most = Between(near, 10, 90);
    return {(most.x0 + most.x1) / 2 + (crop.near_x - kSquare) / kSquare * half, (most.y0 + most.y1) / 2 - (crop.near_y - kSquare) / kSquare * half,
            half * crop.near_half / kSquare};
}

// Every other monster: by hand, else round what hangs on its head, else the top of it.
Square RuleSquare(const HandCrop *hand, std::vector<Part> &parts, std::string &how) {
    See(parts, Camera(hand != nullptr ? hand->turn : 25.0));
    const std::vector<Vec3> points = Points(parts);
    const Square            whole = ReachOf(points).Whole();
    if (hand != nullptr && hand->half > 0) {
        how = "by hand";
        return {whole.x + (hand->x - kSquare) / kSquare * whole.half, whole.y - (hand->y - kSquare) / kSquare * whole.half, whole.half * hand->half / kSquare};
    }
    std::vector<Vec3> head;
    std::size_t       i = 0;
    for (const Part &part : parts) {
        for (const bool on : part.head) {
            if (on) {
                head.push_back(points[i]);
            }
            ++i;
        }
    }
    if (head.size() > 30) {
        how = "head";
        const Reach r = Between(head, 2, 98);
        return {(r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, std::max(r.x1 - r.x0, r.y1 - r.y0) / 2 * 1.2};
    }
    how = "top";
    const Reach  r = Between(points, 1, 99);
    const double half = std::min(r.x1 - r.x0, r.y1 - r.y0) / 2 * 1.08;
    return {(r.x0 + r.x1) / 2, r.y1 - 0.92 * half, half};
}

} // namespace

Face Draw(const Source &source, std::string_view name, int side) {
    Face face;
    try {
        const FormCrop *form = FormCropOf(name);
        const HandCrop *hand = form == nullptr ? HandCropOf(name) : nullptr;
        Model           model(source, name);
        model.Choose();
        if (hand != nullptr && hand->action != nullptr) {
            model.ChooseAction(hand->action);
        }
        std::vector<Part> parts = model.Parts(hand != nullptr ? hand->moment : 0.3);
        if (form == nullptr) {
            if (std::none_of(parts.begin(), parts.end(), [&](const Part &part) { return model.Textured(part.material); })) {
                throw std::runtime_error("no texture: a stand-in shape");
            }
            // A part parked under the ground goes, and with it every piece of its name, as on the approved sheet (the Butterfly: wings alone).
            std::set<std::string> low;
            for (const Part &part : parts) {
                if (std::all_of(part.corners.begin(), part.corners.end(), [](const Corner &c) { return c.at[1] < kBelow; })) {
                    low.insert(part.name);
                }
            }
            const auto goes = [&](const Part &part) { return low.contains(part.name); };
            if (!std::all_of(parts.begin(), parts.end(), goes)) {
                std::erase_if(parts, goes);
            }
        }
        std::erase_if(parts, [](const Part &part) { return part.flags.faces_camera; }); // (light round the monster, not the monster)
        if (parts.empty()) {
            throw std::runtime_error("only light that turns to the camera");
        }
        face.how = "form";
        const Square square = form != nullptr ? FormSquare(*form, parts) : RuleSquare(hand, parts, face.how);
        if (!(square.half > 0) || !std::isfinite(square.half + square.x + square.y)) {
            throw std::runtime_error("a shape with no size");
        }
        Canvas canvas(model, source, side * kFiner, square);
        canvas.Draw(parts);
        face.image = Finished(canvas.Picture(), side);
    } catch (const Stopped &) {
        face.stopped = true;
        face.error = "told to stop";
    } catch (const std::exception &error) {
        face.error = error.what();
    }
    return face;
}

} // namespace coop::faces
