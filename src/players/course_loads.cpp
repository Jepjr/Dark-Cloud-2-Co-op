// course_loads.cpp: see course_loads.hpp. Jep, 2026-12-28.
#include "coop/players/course_loads.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/state/own_textures.hpp"
#include "coop/state/own_words.hpp"

namespace coop {
namespace {

constexpr int              kMonsterStack = 3, kCourseStack = 4; // (the clear event empties the monsters' first: what it leaves is the course's)
constexpr int              kModels[] = {8, 9, 10, 11};           // the ball in its two colours, the pin's two parts
constexpr int              kPictureSlot = 0;                     // of the event's pictures
constexpr std::string_view kFolder = "dungeon/sphida/", kPicture = "sphida_bar", kHole = "dungeon/sphida/gool_a.gltf";
constexpr std::size_t      kParts = 1 + std::size(kModels);      // the picture and the models; the hole's collision last, where a floor has it

// SHARED, lifetime: floor. The course's picture and models as the clear event named them. sum: none: each is a file a script every copy runs names.
struct CourseLoads {
    int       count = 0;
    EventLoad list[kParts];
};
CourseLoads g_course_loads;

template <std::size_t N> bool Fits(char (&to)[N], std::string_view text) {
    if (text.empty() || text.size() >= N) {
        return false;
    }
    std::memcpy(to, text.data(), text.size());
    to[text.size()] = 0;
    return true;
}

// A name of the script's, from the data's root.
std::string Whole(const char *path) {
    const std::string_view named = path != nullptr ? path : "";
    return named.starts_with('/') ? std::string(named.substr(1)) : named.empty() ? std::string() : GetCurrentDir() + std::string(named);
}

void Note(std::string_view path, std::string_view name, int chara) {
    CourseLoads &loads = g_course_loads;
    EventLoad    load{.stack = kCourseStack, .chara = chara, .player = kNoPlayers};
    if (loads.count < static_cast<int>(kParts) && Fits(load.path, path) && Fits(load.name, name)) {
        loads.list[loads.count++] = load;
    }
}

int CharaOfPart(std::size_t part) {
    return part == 0 ? kCoursePicture : part < kParts ? kModels[part - 1] : kCourseHole;
}

// One command of the event script's, as its script gives it: numbers and texts, and where asked a word for its answer.
class Command {
public:
    explicit Command(int no) : no_(no) {}
    Command &Number(int value) {
        RS_STACKDATA &one = values_[count_++];
        one.type = RS_INT;
        one.val.i = value;
        return *this;
    }
    Command &Text(std::string text) {
        std::string &kept = texts_[text_count_];
        kept = std::move(text);
        spans_[text_count_++] = std::span<const char>(kept.c_str(), kept.size() + 1);
        RS_STACKDATA &one = values_[count_++];
        one.type = RS_STR;
        one.val.s = kept.data();
        return *this;
    }
    Command &Answer() {
        RS_STACKDATA &one = values_[count_++];
        one.type = RS_PTR;
        one.val.p = &answer_;
        return *this;
    }
    bool Run() {
        const dc2::script::RunArguments arguments(std::span<RS_STACKDATA>(values_.data(), count_), {}, std::span<RS_STACKDATA>(&answer_, 1),
                                                  std::span<const std::span<const char>>(spans_.data(), text_count_));
        return dc2::script::InvokeRunFunction(EventScript.ext_func_table[no_], arguments, static_cast<int>(count_), no_) != 0;
    }
    int answer() const {
        return answer_.val.i;
    }

private:
    int                                   no_;
    std::array<RS_STACKDATA, 4>           values_{};
    std::array<std::string, 2>            texts_;
    std::array<std::span<const char>, 2>  spans_{};
    RS_STACKDATA                          answer_{};
    std::size_t                           count_ = 0, text_count_ = 0;
};

// The course's things gone, as the game's own script lets them go (minigame.luau delete_sphida_objects).
void ClearAway() {
    for (const int model : kModels) {
        Command(EVENT_EXT_DELETE_CHARA).Number(model).Run();
    }
    Command(EVENT_EXT_DEL_IMG).Number(kPictureSlot).Run();
    Command(EVENT_EXT_SPHIDA_INIT).Run();
}

// The block of the scene's textures a part has its own in; -1: none.
int BlockOf(const EventLoad &load) {
    return load.chara == kCoursePicture ? DngMainScene->event_texb + kPictureSlot : load.chara == kCourseHole ? -1 : DngMainScene->GetCharaTexb(load.chara);
}

// What the load counts on from: the numbers of the two memories, and the pool's free slots as each part is entered.
struct Stood {
    state::ArenaCounts                     monsters, course;
    std::vector<std::vector<mgCTexture *>> pools;
    const state::GiverArenas              *giver = nullptr; // whose those are, as a load counts on from them
};

bool LoadPart(const EventLoad &load) {
    const std::string path = std::string("/") + load.path; // (from the data's root: this copy's own directory now is no matter)
    if (load.chara == kCoursePicture) {
        Command picture(EVENT_EXT_LOAD_IMG);
        // (the object is made behind the picture. The kind of set up that rolls nothing: where all lies is the state's)
        return picture.Number(kCourseStack).Text(path).Number(kPictureSlot).Answer().Run() &&
               Command(EVENT_EXT_SPHIDA_SET_UP).Number(kCourseStack).Number(picture.answer()).Number(EVENT_SPHIDA_SETUP_S17).Run();
    }
    if (load.chara == kCourseHole) {
        return Command(EVENT_EXT_SPHIDA_SET_COL_MODEL).Number(kCourseStack).Text(path).Run();
    }
    return Command(EVENT_EXT_LOAD_CHARA).Number(kCourseStack).Text(path).Text(load.name).Number(load.chara).Run();
}

// The clear event's part of it, once, counting on from `from`.
bool LoadOnce(const std::vector<EventLoad> &course, const Stood *from, Stood &stood) {
    CScene *const          scene = DngMainScene;
    const mgCMemory *const monsters = scene->GetStack(kMonsterStack), *const own = scene->GetStack(kCourseStack);
    ClearAway();
    if (from != nullptr) {
        state::CountFrom(monsters, from->monsters);
        state::CountFrom(own, from->course);
    }
    stood = {state::CountsOf(monsters), state::CountsOf(own), {}};
    Command(EVENT_EXT_DEL_MONSTER).Run();
    scene->battle_area.battle_clear = true; // (this floor's own monsters went for it: that is no clearing of it, which would begin its scene here)
    Command(EVENT_EXT_ASSIGN_STACK).Number(kCourseStack).Run();
    Command(EVENT_EXT_CLEAR_STACK).Number(kCourseStack).Run();
    ResetCourseLoads(); // (noted again as they load)
    bool all = true;
    for (std::size_t i = 0; i < course.size(); ++i) {
        if (from != nullptr) {
            state::OrderPool(from->pools[i], from->giver->textures());
        }
        stood.pools.push_back(state::PoolOrder());
        all = LoadPart(course[i]) && all;
    }
    for (const EventLoad &load : course) { // (till the state is in nobody plays on it, nor sees it)
        if (load.chara >= 0 && load.mode == 0) {
            Command(EVENT_EXT_DELETE_CHARA).Number(load.chara).Run();
        } else if (load.chara >= 0) {
            scene->ResetActive(SCENE_DATA_CHARA, load.chara);
        }
    }
    if (CSphida *const sphida = GetSphidaPtr(); sphida != nullptr) {
        sphida->play_flag = 0;
    }
    return all && GetSphidaPtr() != nullptr;
}

std::string Unlike(const std::vector<EventLoad> &course, const state::GiverArenas &giver) {
    std::string out = giver.Unlike(DngMainScene->GetStack(kCourseStack));
    for (const EventLoad &load : course) {
        if (const int block = BlockOf(load); block >= 0) {
            if (const std::string what = state::TexturesUnlike(block, giver.textures()); !what.empty()) {
                out += (out.empty() ? "" : "; ") + what;
            }
        }
    }
    return out;
}

} // namespace

void ResetCourseLoads() {
    g_course_loads = CourseLoads{};
}

void NoteCoursePicture(const char *path) {
    const std::string whole = CurrentPlace() == Place::kDungeon ? Whole(path) : std::string();
    if (whole.contains(kFolder) && whole.contains(kPicture)) { // (a file; a sprite asks for the texture in it, by its name alone)
        ResetCourseLoads();
        Note(whole, kPicture, kCoursePicture);
    }
}

bool NoteCourseModel(int stack_no, const char *path, const char *name, int chara_no) {
    const int next = g_course_loads.count;
    if (stack_no != kCourseStack || CurrentPlace() != Place::kDungeon || next == 0 || next >= static_cast<int>(kParts) ||
        chara_no != CharaOfPart(static_cast<std::size_t>(next))) {
        return false;
    }
    Note(Whole(path), name != nullptr ? name : "", chara_no);
    return true;
}

std::vector<EventLoad> CourseLoadsNow() {
    const CSphida *const sphida = GetSphidaPtr(); // (none once its memory is another's)
    if (sphida == nullptr || CurrentPlace() != Place::kDungeon || g_course_loads.count != static_cast<int>(kParts)) {
        return {};
    }
    std::vector<EventLoad> course(std::begin(g_course_loads.list), std::end(g_course_loads.list));
    for (EventLoad &load : course) {
        load.mode = load.chara >= 0 && DngMainScene->GetCharacter(load.chara) != nullptr ? 1 : 0;
    }
    if (sphida->col_model != nullptr) {
        EventLoad hole{.stack = kCourseStack, .chara = kCourseHole, .player = kNoPlayers};
        Fits(hole.path, kHole);
        Fits(hole.name, "hole");
        course.push_back(hole);
    }
    return course;
}

bool CourseLoadsSound(const std::vector<EventLoad> &course) {
    if (course.empty()) {
        return true;
    }
    if (course.size() != kParts && course.size() != kParts + 1) {
        return false;
    }
    for (std::size_t i = 0; i < course.size(); ++i) {
        const EventLoad       &load = course[i];
        const std::string_view path(load.path);
        if (load.chara != CharaOfPart(i) || load.stack != kCourseStack || (load.mode != 0 && load.mode != 1) || !path.contains(kFolder) ||
            (load.chara == kCoursePicture && !path.contains(kPicture)) || (load.chara == kCourseHole && path != kHole)) {
            return false;
        }
    }
    return true;
}

bool CourseAlike(const std::vector<EventLoad> &course, const state::GiverArenas &giver) {
    const std::vector<EventLoad> here = CourseLoadsNow();
    return std::ranges::equal(here, course, [](const EventLoad &a, const EventLoad &b) { return std::string_view(a.path) == b.path && a.mode == b.mode; }) &&
           Unlike(course, giver).empty();
}

void LoadCourseAsGiver(const std::vector<EventLoad> &course, const state::GiverArenas &giver) {
    if (EventScript.ext_func_table == nullptr) {
        LogLine("players: the floor's Spheda course is not loaded as the giver's: no event script here");
        return;
    }
    const auto    began = std::chrono::steady_clock::now();
    CScene *const events = std::exchange(EventScene, DngMainScene);
    const void   *monsters = DngMainScene->GetStack(kMonsterStack), *own = DngMainScene->GetStack(kCourseStack);
    Stood         stood, again;
    bool          loaded = LoadOnce(course, nullptr, stood);
    std::string   unlike = loaded ? Unlike(course, giver) : std::string();
    if (loaded && !unlike.empty()) {
        const std::optional<state::ArenaCounts> below = state::CountsToLoadFrom(stood.monsters, giver.AheadOf(monsters)), from = state::CountsToLoadFrom(stood.course, giver.AheadOf(own));
        if (below && from) {
            stood.monsters = *below;
            stood.course = *from;
            for (std::size_t i = 0; i < course.size(); ++i) {
                if (const int block = BlockOf(course[i]); block >= 0) {
                    stood.pools[i] = state::OrderAsGiver(stood.pools[i], block, giver.textures());
                }
            }
            stood.giver = &giver;
            loaded = LoadOnce(course, &stood, again);
            unlike = loaded ? Unlike(course, giver) : std::string();
        }
    }
    EventScene = events;
    LogLine("players: the floor's Spheda course loaded as the giver's in %.0f ms: %s",
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), !loaded ? "a part of it has no file here" : unlike.empty() ? "alike" : unlike.c_str());
}

void CourseLoadsOver() {
    if (EventScript.ext_func_table == nullptr) {
        return;
    }
    CScene *const events = std::exchange(EventScene, DngMainScene);
    ClearAway();
    EventScene = events;
    ResetCourseLoads();
}

std::vector<const mgCMemory *> CourseArenas() {
    return {DngMainScene->GetStack(kMonsterStack), DngMainScene->GetStack(kCourseStack)};
}

} // namespace coop
