// event_program.ipp: event_program.hpp's acts, the last line of the port's luau_runtime.cpp (recipe 2180): the instance of a script
// and its registry references are that file's own. Jep, 2026-12-23.
#include <cstring>
#include <utility>

#include "coop/players/event_program.hpp"

static_assert(coop::AsideProgram{}.thread_ref == LUA_NOREF && coop::AsideProgram{}.item == kUnwritten);

void coop::DropEventProgram(AsideProgram &aside) {
    if (aside.of == state) {
        ReleaseRef(aside.thread_ref);
    }
    aside = AsideProgram{};
}

bool coop::ExchangeEventProgram(const CRunScript *script, AsideProgram &aside) {
    const std::shared_ptr<Instance> instance = OwnedInstance(script);
    if (!instance || state == nullptr) {
        DropEventProgram(aside);
        return false;
    }
    if (aside.of != state || aside.program != instance->program) { // (a script loaded since: the program that was aside is not its)
        DropEventProgram(aside);
        aside.of = state;
        aside.program = instance->program;
    }
    std::swap(aside.thread_ref, instance->thread_ref);
    std::swap(aside.running_no, instance->running_no);
    std::swap(aside.item, deferred_output.val.i);
    std::swap(aside.owner, deferred_owner);
    ++deferred_generation; // (the game's stored answer compares it: one made for a program that is no longer in writes nothing)
    return true;
}

void coop::AnswerEventItem(int item_no) {
    ++deferred_generation; // (a stored answer of the game's own menu is no longer waited for)
    deferred_output.val.i = item_no;
}

coop::EventScriptTable coop::FindEventScriptTable(const CRunScript *script) {
    const std::shared_ptr<Instance> instance = OwnedInstance(script);
    return instance && state != nullptr ? EventScriptTable{.vm = state, .ref = instance->script_ref} : EventScriptTable{};
}

// (A script's local functions are what its program holds of them, by value, each under the name its source gives it; the names are kept in the
// bytecode at every debug level the port compiles with.)
coop::ShotAnswers::ShotAnswers(const CRunScript *script, int program_no, int shot) {
    constexpr const char *kNames[] = {"play_sphida_shot", "ask_retry_after_miss"};
    const int             answers[] = {shot, 0};
    const std::shared_ptr<Instance> instance = OwnedInstance(script);
    if (!instance || instance->broken || state == nullptr) {
        return;
    }
    const int top = lua_gettop(state);
    if (PushProgram(state, *instance, program_no)) {
        const int function = lua_gettop(state);
        for (int n = 1; lua_getupvalue(state, function, n) != nullptr; ++n) {
            lua_Debug told{};
            if (lua_type(state, -1) == LUA_TFUNCTION && lua_getinfo(state, -1, "n", &told) != 0 && told.name != nullptr) {
                for (int i = 0; i < 2; ++i) {
                    at_[i] = std::strcmp(told.name, kNames[i]) == 0 ? n : at_[i];
                }
            }
            lua_pop(state, 1);
        }
        if (at_[0] != 0 && at_[1] != 0) {
            of_ = state;
            function_ = lua_ref(state, function);
            for (int i = 0; i < 2; ++i) {
                lua_getupvalue(state, function, at_[i]);
                own_[i] = lua_ref(state, -1);
                lua_pop(state, 1);
                lua_pushinteger(state, answers[i]);
                lua_pushcclosure(
                    state,
                    [](lua_State *lua) {
                        lua_pushvalue(lua, lua_upvalueindex(1));
                        return 1;
                    },
                    kNames[i], 1);
                lua_setupvalue(state, function, at_[i]);
            }
            ok = true;
        }
    }
    lua_settop(state, top);
}

coop::ShotAnswers::~ShotAnswers() {
    if (!ok || of_ != state) { // (a VM closed meanwhile took them with it)
        return;
    }
    lua_getref(state, function_);
    for (int i = 0; i < 2; ++i) {
        lua_getref(state, own_[i]);
        lua_setupvalue(state, -2, at_[i]);
        ReleaseRef(own_[i]);
    }
    lua_pop(state, 1);
    ReleaseRef(function_);
}
