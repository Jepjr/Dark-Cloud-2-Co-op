// arena_leases.ipp: the arena lease register read and written as plain rows (arena_leases.hpp), the last line of the port's
// mg_memory.cpp (recipe 1599): the register's types are that file's own. Jep, 2026-12-15. It decides nothing (arena_leases.cpp).
#include "coop/state/arena_leases.hpp"

static_assert(static_cast<std::uint64_t>(dc2::memory::LeaseKind::BorrowedView) == coop::state::kLeaseView);

void coop::state::ReadLeases(LeaseReader &reader) {
    auto                 &registry = dc2::memory::Generations();
    const std::lock_guard lock(registry.mutex);
    for (auto entry = registry.values.begin(); entry != registry.values.end(); ++entry) {
        const auto &from = entry->second;
        LeaseRow    row{entry->first, from.generation, from.next_lease, from.next_text, 0, nullptr, nullptr, 0, 0, 0, 0, 0};
        if (from.binding) {
            const auto &bound = *from.binding;
            row.bound = kz::arena::IsLive(bound.root) ? 2 : 1;
            row.root = bound.root.root;
            row.parent = bound.parent;
            row.parent_generation = bound.parent_generation;
            row.parent_lease = bound.parent_lease;
            row.start = bound.start;
            row.bytes = bound.bytes;
            row.role = static_cast<std::uint64_t>(bound.role);
        }
        reader.Row(row);
        reader.Room(from.leases.size(), from.texts.size());
        for (const auto &lease : from.leases) {
            reader.One({lease.start, lease.bytes, lease.id, static_cast<std::uint64_t>(lease.kind)});
        }
        for (const auto &record : from.texts) {
            reader.Record({record.owner, record.backing, record.generation, record.backing_generation, record.allocation, record.start, record.bytes, record.id, record.type,
                           record.text != nullptr, record.text != nullptr ? std::string_view(*record.text) : std::string_view(), &record.resource});
            for (const auto &need : record.dependencies) {
                reader.Need({need.owner, need.generation, need.heap_block});
            }
        }
    }
}

void coop::state::WriteLeaseRow(const LeaseRow &row) {
    auto                 &registry = dc2::memory::Generations();
    const std::lock_guard lock(registry.mutex);
    auto                 &to = registry.values[static_cast<const mgCMemory *>(row.owner)];
    to.generation = row.generation;
    to.next_lease = row.next_lease;
    to.next_text = row.next_text;
    to.leases.clear();
    to.texts.clear();
    to.binding.reset();
    if (row.bound != 0) {
        dc2::memory::ArenaBinding bound;
        if (const auto region = kz::arena::RegionFor(row.root); row.bound == 2 && region) {
            bound.root = *region;
        }
        bound.parent = static_cast<const mgCMemory *>(row.parent);
        bound.parent_generation = row.parent_generation;
        bound.parent_lease = row.parent_lease;
        bound.start = row.start;
        bound.bytes = row.bytes;
        bound.role = static_cast<dc2::memory::BindingRole>(row.role);
        to.binding = bound;
    }
}

void coop::state::WriteLease(const void *row, const Lease &lease) {
    auto                 &registry = dc2::memory::Generations();
    const std::lock_guard lock(registry.mutex);
    registry.values[static_cast<const mgCMemory *>(row)].leases.push_back({lease.start, lease.bytes, lease.id, static_cast<dc2::memory::LeaseKind>(lease.kind)});
}

void coop::state::WriteLeaseRecord(const void *row, const LeaseRecord &record) {
    auto                          &registry = dc2::memory::Generations();
    const std::lock_guard          lock(registry.mutex);
    dc2::memory::AuxiliaryResource to{static_cast<const mgCMemory *>(record.owner), static_cast<const mgCMemory *>(record.backing), record.generation, record.backing_generation,
                                      record.allocation, record.start, record.bytes, record.id, {}, {}, record.type, {}};
    if (record.has_text) {
        to.text = std::make_unique<const std::string>(record.text);
    }
    if (record.loaded != nullptr) {
        to.resource = *record.loaded;
    }
    registry.values[static_cast<const mgCMemory *>(row)].texts.push_back(std::move(to));
}

void coop::state::WriteLeaseNeed(const void *row, const LeaseNeed &need) {
    auto                 &registry = dc2::memory::Generations();
    const std::lock_guard lock(registry.mutex);
    registry.values[static_cast<const mgCMemory *>(row)].texts.back().dependencies.push_back({static_cast<const mgCMemory *>(need.owner), need.generation, need.heap_block});
}

void coop::state::LeasesChanged() {
    const std::lock_guard lock(dc2::memory::Generations().mutex);
    dc2::memory::EndLivenessLocked();
}

void coop::state::TurnRegister(const TurnChange &change) {
    auto                 &registry = dc2::memory::Generations();
    const std::lock_guard lock(registry.mutex);
    for (auto &[owner, state] : registry.values) {
        if (state.binding && state.binding->parent != nullptr) {
            change.Use(state.binding->parent, state.binding->parent_generation, state.binding->parent_lease);
        }
        for (auto &lease : state.leases) {
            lease.id = change.Allocation(owner, lease.id);
        }
        for (auto &record : state.texts) {
            std::uint64_t none = 0;
            change.Use(record.owner, record.generation, none);
            change.Use(record.backing, record.backing_generation, record.allocation);
            for (auto &need : record.dependencies) {
                change.Use(need.owner, need.generation, need.heap_block);
            }
            record.id = change.Record(owner, record.id);
        }
        change.Counts(owner, state.generation, state.next_lease, state.next_text);
    }
    dc2::memory::EndLivenessLocked();
}

const void *coop::state::RecordType(const void *arena, std::uint64_t id) {
    auto                 &registry = dc2::memory::Generations();
    const std::lock_guard lock(registry.mutex);
    const auto            state = registry.values.find(static_cast<const mgCMemory *>(arena));
    if (state == registry.values.end()) {
        return nullptr;
    }
    const auto record = dc2::memory::FindResource(state->second, id);
    return record != state->second.texts.end() && record->id == id ? record->type : nullptr;
}

std::size_t coop::state::NamingLocked(const void *arena, std::uint64_t generation) {
    const auto  *memory = static_cast<const mgCMemory *>(arena);
    std::size_t  naming = 0;
    for (const auto &[owner, state] : dc2::memory::Generations().values) {
        naming += state.binding && state.binding->parent == memory && state.binding->parent_generation == generation ? 1 : 0;
        for (const auto &record : state.texts) {
            const bool needs = std::ranges::any_of(record.dependencies, [&](const auto &need) { return need.owner == memory; });
            naming += record.owner == memory || record.backing == memory || needs ? 1 : 0;
        }
    }
    return naming;
}

std::size_t coop::state::EndDeadBindingsLocked(const void *arena, std::uint64_t made) {
    const auto *memory = static_cast<const mgCMemory *>(arena);
    std::size_t ended = 0;
    for (auto &[owner, state] : dc2::memory::Generations().values) {
        if (state.binding && state.binding->parent == memory && EndsAtRecordedBegin(state.binding->parent_generation, made)) {
            state.binding->parent_generation = kEndedTurn;
            ++ended;
        }
    }
    return ended;
}
