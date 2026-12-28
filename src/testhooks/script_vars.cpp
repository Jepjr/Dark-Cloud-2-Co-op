// script_vars.cpp: what the place's event script keeps in its variables (s10-own-event; debug\notes\own-event.md landing 2). Jep, 2026-12-23.
// The players' own events run side by side in the one loaded script, each with its own coroutine; its variables are one for all, so an own
// event may write none. debug\scratch's scan says that by name; this looks at a running one.
// DC2_ROW_SCRIPT_VARS=<tick>;<tick>;...: at each, every number, truth and text the event script's functions reach (through their variables, the
// tables there and the functions of the libraries they use) is read, and from the second look on
//   "row: script vars tick=<t> values=<n> changed=<k> deep=<how many places lay too deep to look> looked=<functions and tables> [<where> ..]"
// (where: <module>:<line of the function>#<number of its variable>, then .<key> into a table). Reads alone: it pushes and pops on the VM's stack.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

constexpr int kDeepest = 100;

struct ScriptLook {
    std::map<std::string, std::string> values;
    std::set<const void *>             seen;
    int                                deep = 0;
};

// LOCAL, lifetime: process. The look's own bookkeeping.
struct ScriptVars {
    bool                               read = false;
    std::vector<long long>             ticks;
    bool                               any = false;
    std::map<std::string, std::string> before;
};
ScriptVars g_script_vars;

std::string ModuleOf(const char *source) {
    std::string name = source != nullptr ? source : "?";
    for (char &c : name) {
        c = c == '\\' ? '/' : c == ' ' ? '_' : c;
    }
    const auto at = name.rfind("scripts/");
    return at != std::string::npos ? name.substr(at + 8) : name;
}

// A number or a truth as text; a text itself. (Never lua_tostring of a number: that writes it over in the VM.)
std::string PlainValue(lua_State *vm) {
    char text[40];
    switch (lua_type(vm, -1)) {
        case LUA_TNUMBER:
            std::snprintf(text, sizeof text, "%.17g", lua_tonumberx(vm, -1, nullptr));
            return text;
        case LUA_TBOOLEAN:
            return lua_toboolean(vm, -1) != 0 ? "true" : "false";
        case LUA_TSTRING:
            return std::string("'") + lua_tolstring(vm, -1, nullptr);
        case LUA_TNIL:
            return "nil";
        default:
            return "";
    }
}

// The value on the VM's top, looked at and left there.
void Look(lua_State *vm, const std::string &where, ScriptLook &look, int depth) {
    if (const std::string plain = PlainValue(vm); !plain.empty()) {
        look.values[where] = plain;
        return;
    }
    const int type = lua_type(vm, -1);
    if ((type != LUA_TFUNCTION && type != LUA_TTABLE) || !look.seen.insert(lua_topointer(vm, -1)).second) {
        return;
    }
    if (depth >= kDeepest || lua_checkstack(vm, 4) == 0) {
        ++look.deep;
        return;
    }
    if (type == LUA_TFUNCTION) {
        lua_Debug about{};
        lua_getinfo(vm, -1, "s", &about);
        const std::string from = ModuleOf(about.source) + ":" + std::to_string(about.linedefined) + "#";
        for (int i = 1; lua_getupvalue(vm, -1, i) != nullptr; ++i) {
            Look(vm, from + std::to_string(i), look, depth + 1);
            lua_pop(vm, 1);
        }
        return;
    }
    lua_pushnil(vm);
    while (lua_next(vm, -2) != 0) {
        std::string key = "?";
        if (lua_type(vm, -2) == LUA_TSTRING) {
            key = lua_tolstring(vm, -2, nullptr);
        } else if (lua_type(vm, -2) == LUA_TNUMBER) {
            key = std::to_string(static_cast<long long>(lua_tonumberx(vm, -2, nullptr)));
        }
        Look(vm, where + "." + key, look, depth + 1);
        lua_pop(vm, 1);
    }
}

// Every value the place's event script reaches now.
ScriptLook LookNow() {
    ScriptLook                   look;
    const coop::EventScriptTable table = coop::FindEventScriptTable(&EventScript);
    if (table.vm != nullptr && lua_checkstack(table.vm, 4) != 0) {
        lua_getref(table.vm, table.ref);
        Look(table.vm, "script", look, 0);
        lua_pop(table.vm, 1);
    }
    return look;
}

} // namespace

std::uint64_t coop::testhooks::ScriptVarsSum(int &values) {
    const ScriptLook look = LookNow();
    std::uint64_t    sum = 14695981039346656037ull;
    for (const auto &[name, value] : look.values) {
        for (const char c : name + "=" + value + ";") {
            sum = (sum ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        }
    }
    values = static_cast<int>(look.values.size());
    return sum;
}

void coop::testhooks::ScriptVarsFrame(long long at, void (*say)(const char *)) {
    ScriptVars &mine = g_script_vars;
    if (!mine.read) {
        mine.read = true;
        for (const char *text = std::getenv("DC2_ROW_SCRIPT_VARS"); text != nullptr && *text != 0;) {
            mine.ticks.push_back(std::atoll(text));
            text = std::strchr(text, ';');
            text = text != nullptr ? text + 1 : nullptr;
        }
    }
    if (mine.ticks.empty() || at < mine.ticks.front()) {
        return;
    }
    mine.ticks.erase(mine.ticks.begin());
    ScriptLook look = LookNow();
    if (mine.any) {
        std::string where;
        int         changed = 0;
        for (const auto &[name, value] : look.values) {
            const auto before = mine.before.find(name);
            if (before == mine.before.end() || before->second != value) {
                ++changed;
                where += changed <= 8 ? " " + name : "";
            }
        }
        for (const auto &[name, value] : mine.before) {
            if (!look.values.contains(name)) {
                ++changed;
                where += changed <= 8 ? " " + name : "";
            }
        }
        say(("row: script vars tick=" + std::to_string(at) + " values=" + std::to_string(look.values.size()) + " changed=" + std::to_string(changed) +
             " deep=" + std::to_string(look.deep) + " looked=" + std::to_string(look.seen.size()) + where)
                .c_str());
    }
    mine.any = true;
    mine.before = std::move(look.values);
}
