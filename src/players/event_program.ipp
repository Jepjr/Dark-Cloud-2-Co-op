// event_program.ipp: event_program.hpp's acts, the last line of the port's luau_runtime.cpp (recipe 2180): the instance of a script
// and its registry references are that file's own. Jep, 2026-12-23.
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
