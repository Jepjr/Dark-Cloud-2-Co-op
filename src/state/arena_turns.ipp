// arena_turns.ipp: this copy's numbers of a place's arenas made the giver's (part of arena_leases.cpp; s10-floor-word-late). Jep, 2026-12-24.
// Two who load one floor, neither having heard that the other stands there, count its arenas each from their own history: every thing of
// it lies alike, under another turn's number. The one who comes takes the giver's numbers, in one step before the giver's world goes in
// (snapshot_bytes.cpp), and nobody loads or waits. Only in one place built alike (link_state.ipp OneBuild: one build of a dungeon
// floor, or a town loaded by the giver's own record, and there no arena begun since that record; any other town loads again), and only where everything agrees: each allocation and each record of an arena, one by one
// in their order, in start, bytes, kind and type, and as many of them; any other difference is refused as before (Unalike says which).
// Who holds such a number, all of them:
// - the register: turns, allocations, records, what these need, bindings, the counts the next load goes on from (TurnRegister);
// - the loaded things the records keep, by their kinds' walks (TurnFields): a kind with no walk, and nothing is taken;
// - what the port keeps outside the state: motion sets (character_motion.cpp), texture animations (mg_tanime.cpp), characters' pictures
//   (model_assets.cpp), each by its CoopTurn function; the sound ports' banks (snd_mngr.cpp PortInfo); the file cache (dataread.cpp), which
//   is ended, and its files are read again. A healing effect's entry (effscript.cpp RecoveryEffects) is left to die with its turn: the
//   effect it is of is this copy's own, and the giver's world has none of it;
// - co-op's own: the records held from the last take (g_held), which were made in play (g_values);
// - the world's memory: the giver's bytes go over it in the same step.
// A number of an earlier turn is of a dead thing. It is ended (kEndedTurn): the giver's turn may be that very number.

struct ArenaTurn {
    std::uint64_t                          from = 0, to = 0, next_lease = 0, next_text = 0;
    std::map<std::uint64_t, std::uint64_t> allocations, records; // here, there
};

class Turns final : public coop::state::TurnChange {
public:
    std::map<const void *, ArenaTurn> arenas;

    void Counts(const void *arena, std::uint64_t &generation, std::uint64_t &next_lease, std::uint64_t &next_text) const override {
        if (const auto turn = arenas.find(arena); turn != arenas.end()) {
            generation = turn->second.to;
            next_lease = turn->second.next_lease;
            next_text = turn->second.next_text;
        }
    }
    void Use(const void *arena, std::uint64_t &generation, std::uint64_t &allocation) const override {
        const auto turn = arenas.find(arena);
        if (turn == arenas.end()) {
            return;
        }
        const auto to = turn->second.allocations.find(allocation);
        if (generation != turn->second.from || (allocation != 0 && to == turn->second.allocations.end())) {
            generation = coop::state::kEndedTurn;
            return;
        }
        generation = turn->second.to;
        allocation = allocation != 0 ? to->second : 0;
    }
    std::uint64_t Allocation(const void *arena, std::uint64_t id) const override {
        return Of(arena, id, &ArenaTurn::allocations);
    }
    std::uint64_t Record(const void *arena, std::uint64_t id) const override {
        return Of(arena, id, &ArenaTurn::records);
    }

private:
    std::uint64_t Of(const void *arena, std::uint64_t id, std::map<std::uint64_t, std::uint64_t> ArenaTurn::*ids) const {
        const auto turn = arenas.find(arena);
        if (turn == arenas.end()) {
            return id;
        }
        const auto to = (turn->second.*ids).find(id);
        return to != (turn->second.*ids).end() ? to->second : 0; // (none is numbered 0: a dead one's)
    }
};

void TurnKept(const Turns &turns, const void *row, Kept &kept) {
    LeaseRecord  &r = kept.record;
    std::uint64_t none = 0;
    turns.Use(r.owner, r.generation, none);
    turns.Use(r.backing, r.backing_generation, r.allocation);
    r.id = turns.Record(row, r.id);
    for (LeaseNeed &need : kept.needs) {
        turns.Use(need.owner, need.generation, need.heap_block);
    }
    for (std::size_t at = 0; at + sizeof(PartWords) <= kept.parts.size(); at += sizeof(PartWords)) {
        PartWords words{};
        std::memcpy(&words, kept.parts.data() + at, sizeof words);
        turns.Use(reinterpret_cast<const void *>(static_cast<std::uintptr_t>(words.owner)), words.generation, words.heap_block);
        std::memcpy(kept.parts.data() + at, &words, sizeof words);
    }
}

// The row as it is with the giver's numbers.
void TurnRow(const Turns &turns, OwnRow &row) {
    turns.Use(row.row.parent, row.row.parent_generation, row.row.parent_lease);
    for (Lease &lease : row.leases) {
        lease.id = turns.Allocation(row.row.owner, lease.id);
    }
    for (Kept &kept : row.records) {
        TurnKept(turns, row.row.owner, kept);
    }
    turns.Counts(row.row.owner, row.row.generation, row.row.next_lease, row.row.next_text);
}

const OwnRow *RowIn(const std::vector<OwnRow> &rows, const void *arena) {
    const auto row = std::find_if(rows.begin(), rows.end(), [&](const OwnRow &r) { return r.row.owner == arena; });
    return row != rows.end() ? &*row : nullptr;
}

// What of an arena is not alike on the two copies, its numbers aside. All alike: empty.
std::string Unalike(const OwnRow &own, const OwnRow &giver) {
    const auto differ = [](const char *what, std::size_t there, std::size_t here) {
        return std::to_string(there) + " " + what + " there and " + std::to_string(here) + " here";
    };
    const LeaseRow &a = own.row, &b = giver.row;
    if (a.bound != b.bound || a.root != b.root || a.parent != b.parent || a.start != b.start || a.bytes != b.bytes || a.role != b.role) {
        return "bound elsewhere";
    }
    if (own.leases.size() != giver.leases.size()) { // (the first of them that is another: which one the other copy has not)
        const std::size_t both = std::min(own.leases.size(), giver.leases.size());
        std::size_t       at = 0;
        while (at < both && own.leases[at].start == giver.leases[at].start && own.leases[at].bytes == giver.leases[at].bytes && own.leases[at].kind == giver.leases[at].kind) {
            ++at;
        }
        const auto one = [&](const OwnRow &row) {
            return at < row.leases.size() ? std::to_string(row.leases[at].bytes) + " bytes at " + std::to_string(row.leases[at].start - row.row.start) : std::string("none");
        };
        return differ("allocations", giver.leases.size(), own.leases.size()) + ", the first other is " + std::to_string(at + 1) + ": " + one(giver) + " there, " + one(own) + " here";
    }
    if (own.records.size() != giver.records.size()) {
        return differ("records", giver.records.size(), own.records.size());
    }
    for (std::size_t i = 0; i < own.leases.size(); ++i) {
        const Lease &x = own.leases[i], &y = giver.leases[i];
        if (x.start != y.start || x.bytes != y.bytes || x.kind != y.kind) {
            return "allocation " + std::to_string(i + 1) + " is another";
        }
    }
    for (std::size_t i = 0; i < own.records.size(); ++i) {
        const Kept        &x = own.records[i], &y = giver.records[i];
        const LeaseRecord &p = x.record, &q = y.record;
        if (p.start != q.start || p.bytes != q.bytes || p.type != q.type || p.owner != q.owner || p.backing != q.backing || p.has_text != q.has_text || x.text != y.text ||
            static_cast<bool>(x.loaded) != giver.loaded[i]) {
            return "record " + std::to_string(i + 1) + " is another";
        }
    }
    return {};
}

// Whether every number the row holds of other arenas is the giver's once they are taken.
bool NumbersMeet(const Turns &turns, const OwnRow &own, const OwnRow &giver) {
    OwnRow turned = own;
    TurnRow(turns, turned);
    if (turned.row.parent_generation != giver.row.parent_generation || turned.row.parent_lease != giver.row.parent_lease) {
        return false;
    }
    for (std::size_t i = 0; i < turned.records.size(); ++i) {
        const Kept        &x = turned.records[i], &y = giver.records[i];
        const LeaseRecord &p = x.record, &q = y.record;
        if (p.generation != q.generation || p.backing_generation != q.backing_generation || p.allocation != q.allocation ||
            !std::equal(x.needs.begin(), x.needs.end(), y.needs.begin(), y.needs.end(), [](const LeaseNeed &m, const LeaseNeed &n) {
                return m.owner == n.owner && m.generation == n.generation && m.heap_block == n.heap_block;
            })) {
            return false;
        }
    }
    return true;
}

// Which arenas' numbers this copy can take, those in `apart` and those `alike` does not allow left out; `why`: of each it can not, what differs. A loaded thing of a kind
// no walk is known of may hold any arena's number: none is taken.
Turns TurnsToTake(const std::vector<OwnRow> &here, const std::vector<OwnRow> &giver, const std::vector<const void *> &apart, const coop::state::BuiltAlike &alike,
                  std::map<const void *, std::string> &why) {
    Turns turns;
    if (!alike.place || coop::SwitchOn(coop::TestSwitch::kTurnsRefused)) {
        return turns;
    }
    for (const OwnRow &own : here) {
        for (const Kept &kept : own.records) {
            if (kept.loaded && kept.record.type != nullptr && !KindOf(kept.record.type)) {
                why[own.row.owner] = "a loaded thing of no known kind";
                return turns;
            }
        }
    }
    for (const OwnRow &row : giver) {
        const OwnRow *const own = RowIn(here, row.row.owner);
        if (own == nullptr || own->row.generation == row.row.generation || std::find(apart.begin(), apart.end(), row.row.owner) != apart.end()) {
            continue;
        }
        if (!alike.May(At(row.row.owner), row.row.generation)) {
            why[row.row.owner] = "begun there since its load record";
            continue;
        }
        if (std::string differs = Unalike(*own, row); !differs.empty()) {
            why[row.row.owner] = std::move(differs);
            continue;
        }
        ArenaTurn &turn = turns.arenas[row.row.owner];
        turn = {own->row.generation, row.row.generation, row.row.next_lease, row.row.next_text, {}, {}};
        for (std::size_t i = 0; i < row.leases.size(); ++i) {
            turn.allocations[own->leases[i].id] = row.leases[i].id;
        }
        for (std::size_t i = 0; i < row.records.size(); ++i) {
            turn.records[own->records[i].record.id] = row.records[i].record.id;
        }
    }
    for (bool left = true; left;) { // (one that names an arena which stays another's is another's too)
        left = false;
        for (auto turn = turns.arenas.begin(); turn != turns.arenas.end();) {
            if (NumbersMeet(turns, *RowIn(here, turn->first), *RowIn(giver, turn->first))) {
                ++turn;
                continue;
            }
            why[turn->first] = "it names an arena not alike";
            turn = turns.arenas.erase(turn);
            left = true;
        }
    }
    return turns;
}

// The handles a loaded thing holds, changed where they lie: the thing stays the same object for whoever shares it, so each is walked once.
class TurnFields final : public CoopValueFields {
public:
    explicit TurnFields(const Turns &turns) : turns_(turns) {}
    int changed = 0;

    void Walk(const std::shared_ptr<const void> &value, const void *type) {
        const std::optional<ValueKind> kind = value && type != nullptr ? KindOf(type) : std::nullopt;
        if (kind && walked_.insert(value.get()).second) {
            std::shared_ptr<const void> one = value;
            kind->walk(*this, one);
        }
    }
    bool Reading() const override {
        return false;
    }
    bool Turning() const override {
        return true;
    }
    void Word(std::uint64_t &) override {}
    void Place(void *&) override {}
    void Name(std::optional<std::string> &) override {}
    void Buffer(dc2::memory::ArenaBuffer &buffer) override {
        auto          w = std::bit_cast<BufferWords>(buffer);
        std::uint64_t none = 0;
        turns_.Use(w.owner, w.owner_generation, none);
        turns_.Use(w.backing, w.backing_generation, w.allocation);
        Set(buffer, w);
    }
    void Handle(dc2::memory::ArenaResource &handle) override {
        auto w = std::bit_cast<HandleWords>(handle);
        w.resource = turns_.Record(w.owner, w.resource);
        Set(handle, w);
    }
    void Lifetime(dc2::memory::ArenaLifetime &lifetime) override {
        auto w = std::bit_cast<LifetimeWords>(lifetime);
        turns_.Use(w.owner, w.generation, w.heap_block);
        Set(lifetime, w);
    }
    void Binding(dc2::world::FrameNameBinding &binding) override {
        BindingFields(*this, binding);
    }
    void Piece(dc2::world::PieceView &piece) override {
        PieceFields(*this, piece);
        auto &graph = piece.*MemberOf(PieceGraph{});
        auto  handle = std::bit_cast<dc2::memory::ArenaResource>(graph);
        Handle(handle);
        graph = std::bit_cast<dc2::world::FrameGraph>(handle);
    }
    std::size_t Count(std::size_t count) override {
        return count;
    }
    bool Shared(int field, std::shared_ptr<const void> &value) override {
        return field == 0 || !value || !walked_.insert(value.get()).second; // (a model's own words: its file and its number there, no handle)
    }

private:
    template <typename Held, typename Words>
    void Set(Held &handle, const Words &words) {
        const auto to = std::bit_cast<Held>(words);
        changed += std::memcmp(&handle, &to, sizeof to) != 0 ? 1 : 0;
        handle = to;
    }

    const Turns           &turns_;
    std::set<const void *> walked_;
};
