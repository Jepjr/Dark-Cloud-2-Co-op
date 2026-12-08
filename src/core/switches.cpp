// switches.cpp: the test switch table (switches.hpp; design-principles E2). Jep, 2026-12-08.
#include "coop/core/switches.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>

// The table's texts name files with doubled backslashes. One backslash before a letter that is no escape is an error in this
// file (here), and one before t, v, n, r, f, a or b is a control character, which the static_asserts under the table refuse.
#if defined(__clang__)
#pragma clang diagnostic error "-Wunknown-escape-sequence"
#elif defined(_MSC_VER)
#pragma warning(error : 4129)
#endif

namespace coop {
namespace {

struct SwitchLine {
    TestSwitch  which;
    const char *name;      // in DC2_MUTATE
    const char *added;     // E2: deleted at the weekly sweep after its row and twin are proved
    const char *row;       // the row it twins (debug\test\tests)
    const char *turns_off; // the fix it takes away
};

constexpr SwitchLine kSwitches[] = {
#define COOP_SWITCH(which, name, added, row, turns_off) {TestSwitch::which, name, added, row, turns_off},
#include "coop/core/switches.inc"
#undef COOP_SWITCH
};
static_assert(std::size(kSwitches) == static_cast<int>(TestSwitch::kCount), "one line a switch, in enum order");

// The two looks at the table's texts, each line of the table on its own: the compiler ends one evaluation at 1,048,576 steps
// (-fconstexpr-steps), and a single one that compared every pair of names passed that at the 543rd switch.

// No name twice: a union merge of switches.inc (.gitattributes) keeps both sides' lines, and two branches may pick one name. Names
// are compared as numbers (64-bit FNV-1a), each worked out once; a line's look is one pass over the numbers.
constexpr std::uint64_t NameKey(const char *name) {
    std::uint64_t key = 0xcbf29ce484222325u;
    for (; *name != 0; ++name) {
        key = (key ^ static_cast<unsigned char>(*name)) * 0x100000001b3u;
    }
    return key;
}
#define COOP_SWITCH(which, name, added, row, turns_off) constexpr std::uint64_t kKeyOf_##which = NameKey(name);
#include "coop/core/switches.inc"
#undef COOP_SWITCH
constexpr std::uint64_t kNameKeys[] = {
#define COOP_SWITCH(which, name, added, row, turns_off) kKeyOf_##which,
#include "coop/core/switches.inc"
#undef COOP_SWITCH
};
constexpr bool Once(std::uint64_t key) {
    int found = 0;
    for (const std::uint64_t listed : kNameKeys) {
        found += listed == key;
    }
    return found == 1;
}
#define COOP_SWITCH(which, name, added, row, turns_off)                                                                        \
    static_assert(Once(kKeyOf_##which), "a switch name twice in switches.inc: rename one (a merge kept both sides' lines)");
#include "coop/core/switches.inc"
#undef COOP_SWITCH

constexpr bool Plain(const char *text) {
    for (; *text != 0; ++text) {
        if (static_cast<unsigned char>(*text) < 0x20) {
            return false;
        }
    }
    return true;
}
#define COOP_SWITCH(which, name, added, row, turns_off)                                                                        \
    static_assert(Plain(name) && Plain(added) && Plain(row) && Plain(turns_off),                                               \
                  "a control character in the switch table: a path written with one backslash (src\\view: \\v)");
#include "coop/core/switches.inc"
#undef COOP_SWITCH

// CONST: which switches DC2_MUTATE turned on, read at the first ask, and whether they are held off (SwitchesHold): the same on
// every copy at every tick. The runner gives every copy of a row one environment (debug\test\dcq\game.py, Run.start: DC2_MUTATE
// and DC2_MOMENT_LOAD alike), and the hold ends at the moment's tick, the same tick on every copy. So the step may read them: a
// twin changes every copy alike. Not SHARED: nothing to carry or sum (a joiner's come from its own environment, set alike).
struct Read {
    bool done = false;
    bool on[static_cast<int>(TestSwitch::kCount)] = {};
    bool held = false;
};

Read g_read;

// Whether the comma-separated list names this name exactly.
bool Names(const char *list, const char *name) {
    const std::size_t length = std::strlen(name);
    for (const char *at = list; *at != 0;) {
        const char *end = std::strchr(at, ',');
        const std::size_t size = end != nullptr ? static_cast<std::size_t>(end - at) : std::strlen(at);
        if (size == length && std::strncmp(at, name, length) == 0) {
            return true;
        }
        at += size + (end != nullptr ? 1 : 0);
    }
    return false;
}

} // namespace

bool SwitchOn(TestSwitch which) {
    if (!g_read.done) {
        const char *list = std::getenv("DC2_MUTATE");
        for (const SwitchLine &line : kSwitches) {
            g_read.on[static_cast<int>(line.which)] = list != nullptr && Names(list, line.name);
        }
        g_read.done = true;
    }
    return g_read.on[static_cast<int>(which)] && !g_read.held;
}

void SwitchesHold(bool held) {
    g_read.held = held;
}

} // namespace coop
