// arena_leases.cpp: the arena leases as values beside the set (own_words.hpp). Jep, 2026-12-15. The register says which allocation
// of which arena is live, by numbers each arena counts; the world's handles hold those numbers, and every script's liveness check
// asks it, so its rows go with them: those whose arena's head lies in the set. Two things of a row are each copy's own: the root
// mapping's identity (Kazarov counts it per process: read here again), and a loaded record (a model's document, a file's bytes, a
// frame graph), which a put keeps where this copy's is the same one: the same arena, allocation, extent, number, type and needs.
// One kind is made anew at each change of what a character has (character.cpp PublishResources: its skin, its weapon, its trail), under
// the next number: which arenas its parts came from. Its number and its list tell the giver's history, no load's, so the list goes as
// values and this copy's newest of that character stands for the giver's, with the giver's list.
#include "coop/state/arena_leases.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <thread>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/image.hpp"
#include "coop/state/load_record.hpp"
#include "coop/state/own_textures.hpp"
#include "coop/state/own_words.hpp"
#include "coop/state/snapshot.hpp"

using coop::state::Lease;
using coop::state::LeaseNeed;
using coop::state::LeaseRecord;
using coop::state::LeaseRow;
using coop::state::kLeaseView;
using coop::state::SetRanges;
using coop::state::SideReader;
using coop::state::SideWriter;

namespace {

using dc2::character::ResourceProducer;
using dc2::character::ResourceState;

// The register's word for that kind is private to ArenaResource; an explicit instantiation may name it.
const void *ResourceType();
template <const unsigned char *Key>
struct TellsType {
    friend const void *ResourceType() {
        return Key;
    }
};
template struct TellsType<&dc2::memory::ArenaResource::type_key<ResourceState>>;

struct Kept {
    LeaseRecord                 record; // (its text and loaded below, not the pointers it was told with)
    std::string                 text;
    std::shared_ptr<const void> loaded;
    std::vector<LeaseNeed>      needs;
    std::string                 parts; // (a ResourceState's producers, as bytes)
    bool                        in_play = false; // made in play, not by a load (CoopSeamValueStored)
    std::string                 value;           // (in play: its fields, ValueOut)
};
struct OwnRow {
    LeaseRow           row;
    std::vector<Lease> leases;
    std::vector<Kept>  records;
    std::vector<bool>  loaded; // (read from a set: which records the giver's copy had a loaded thing of)
};

constexpr std::uint64_t kMostInside = std::uint64_t{1} << 28; // (the giver's word, bounded as a block is: snapshot_bytes.cpp kMostBlock)

std::vector<OwnRow> g_held; // LOCAL, lifetime: process. The rows of the last set this copy took: their loaded records are kept from ending.

std::uint64_t At(const void *address) {
    return reinterpret_cast<std::uintptr_t>(address);
}

struct PartWords { // a ResourceProducer as plain words
    std::int32_t  channel, index;
    std::uint64_t owner, generation, heap_block;
};
static_assert(sizeof(PartWords) == sizeof(ResourceProducer) && std::is_trivially_copyable_v<ResourceProducer>);

std::string PartsOf(const ResourceState &state) {
    return {reinterpret_cast<const char *>(state.producers.data()), state.producers.size() * sizeof(ResourceProducer)};
}

// This copy's rows of the arenas whose heads lie in `heads`, in their order.
template <typename Heads>
std::vector<OwnRow> Rows(const Heads &heads) {
    class All final : public coop::state::LeaseReader {
    public:
        explicit All(const Heads &in) : heads_(in) {}
        std::vector<OwnRow> rows;

        void Row(const LeaseRow &row) override {
            in_ = heads_.Holds(row.owner);
            if (in_) {
                rows.push_back({row, {}, {}, {}});
            }
        }
        void Room(std::size_t leases, std::size_t records) override { // (thousands in one arena: grown by doubling, all were moved each time)
            if (in_) {
                rows.back().leases.reserve(leases);
                rows.back().records.reserve(records);
            }
        }
        void One(const Lease &lease) override {
            if (in_) {
                rows.back().leases.push_back(lease);
            }
        }
        void Record(const LeaseRecord &record) override {
            if (in_) {
                rows.back().records.push_back({record, std::string(record.text), *record.loaded, {}, {}});
                if (record.type == ResourceType() && *record.loaded) {
                    rows.back().records.back().parts = PartsOf(*static_cast<const ResourceState *>(record.loaded->get()));
                }
            }
        }
        void Need(const LeaseNeed &need) override {
            if (in_) {
                rows.back().records.back().needs.push_back(need);
            }
        }

    private:
        const Heads &heads_;
        bool         in_ = false;
    };
    All all(heads);
    coop::state::ReadLeases(all);
    std::sort(all.rows.begin(), all.rows.end(), [](const OwnRow &a, const OwnRow &b) { return At(a.row.owner) < At(b.row.owner); });
    return std::move(all.rows);
}

bool SamePlace(const Kept &a, const Kept &b) {
    const LeaseRecord &x = a.record, &y = b.record;
    return x.allocation == y.allocation && x.start == y.start && x.bytes == y.bytes && x.owner == y.owner && x.backing == y.backing &&
           x.generation == y.generation && x.backing_generation == y.backing_generation && x.type == y.type;
}

bool Same(const Kept &a, const Kept &b) {
    return a.record.id == b.record.id && SamePlace(a, b) && a.parts == b.parts &&
           std::equal(a.needs.begin(), a.needs.end(), b.needs.begin(), b.needs.end(), [](const LeaseNeed &p, const LeaseNeed &q) {
               return p.owner == q.owner && p.generation == q.generation && p.heap_block == q.heap_block;
           });
}

// Of one arena's records, the one that stands for the giver's: the same, or of a character's parts the newest. None: null.
const Kept *StandsFor(const std::vector<Kept> &here, const Kept &named) {
    // (in the order of their numbers, but for those only retained: RecordOf. Thousands in one arena, each asked for: found by its number, never by a walk)
    const auto same = std::lower_bound(here.begin(), here.end(), named.record.id, [](const Kept &kept, std::uint64_t id) { return kept.record.id < id; });
    if (same != here.end() && same->loaded && Same(*same, named)) {
        return &*same;
    }
    const Kept *newest = nullptr;
    for (const Kept &kept : here) {
        if (!kept.loaded) {
            continue;
        }
        if (Same(kept, named)) {
            return &kept;
        }
        if (named.record.type == ResourceType() && SamePlace(kept, named) && (newest == nullptr || kept.record.id > newest->record.id)) {
            newest = &kept;
        }
    }
    return newest;
}

// This copy's parts record with the giver's list in it; null: a word of the list is none a list can hold (an arena the giver's rows tell).
template <typename Known>
std::shared_ptr<const void> WithParts(const Kept &own, const Kept &named, const Known &known) {
    auto made = std::make_shared<ResourceState>(*static_cast<const ResourceState *>(own.loaded.get()));
    made->producers.clear();
    if (named.parts.size() % sizeof(PartWords) != 0 || !std::all_of(named.needs.begin(), named.needs.end(), [&](const LeaseNeed &need) { return known(At(need.owner)); })) {
        return nullptr;
    }
    for (std::size_t at = 0; at < named.parts.size(); at += sizeof(PartWords)) {
        PartWords words{};
        std::memcpy(&words, named.parts.data() + at, sizeof words);
        if (words.channel < 0 || words.channel > static_cast<int>(dc2::character::ResourceChannel::Sword) || words.index < 0 || (words.owner != 0 && !known(words.owner))) {
            return nullptr;
        }
        made->producers.push_back(std::bit_cast<ResourceProducer>(words));
    }
    return made;
}

const void *GetPointer(SideReader &in) {
    return reinterpret_cast<const void *>(static_cast<std::uintptr_t>(in.Word()));
}

static_assert(sizeof(Lease) == 4 * sizeof(std::uint64_t) && sizeof(LeaseNeed) == 3 * sizeof(std::uint64_t)); // (written whole, read back word by word: GetRow)
constexpr std::size_t kRowWords = 14, kRecordWords = 14; // (PutRow's words of a row and of a record, their lists' and texts' sizes among them)

std::size_t RowBytes(const OwnRow &row) {
    std::size_t bytes = kRowWords * sizeof(std::uint64_t) + row.leases.size() * sizeof(Lease);
    for (const Kept &kept : row.records) {
        bytes += kRecordWords * sizeof(std::uint64_t) + kept.text.size() + kept.parts.size() + kept.value.size() + kept.needs.size() * sizeof(LeaseNeed);
    }
    return bytes;
}

void PutRow(SideWriter &out, const OwnRow &row) {
    const LeaseRow &r = row.row;
    out.Words({At(r.owner), At(r.root), At(r.parent), r.generation, r.next_lease, r.next_text, r.bound, r.parent_generation, r.parent_lease, r.start, r.bytes, r.role});
    out.Word(row.leases.size());
    out.Bytes(row.leases.data(), row.leases.size() * sizeof(Lease));
    out.Word(row.records.size());
    for (const Kept &kept : row.records) {
        const LeaseRecord &record = kept.record;
        out.Words({At(record.owner), At(record.backing), At(record.type), record.generation, record.backing_generation, record.allocation, record.start, record.bytes, record.id,
                   std::uint64_t{record.has_text ? 1u : 0u} + (kept.loaded ? 2u : 0u) + (kept.in_play ? 4u : 0u)});
        out.Text(kept.text);
        out.Text(kept.parts);
        out.Text(kept.value);
        out.Word(kept.needs.size());
        out.Bytes(kept.needs.data(), kept.needs.size() * sizeof(LeaseNeed));
    }
}

// A row read back; loaded says per record whether the giver's had a loaded thing.
OwnRow GetRow(SideReader &in, std::vector<bool> &loaded) {
    OwnRow row{};
    row.row.owner = GetPointer(in);
    row.row.root = GetPointer(in);
    row.row.parent = GetPointer(in);
    for (std::uint64_t *word : {&row.row.generation, &row.row.next_lease, &row.row.next_text, &row.row.bound, &row.row.parent_generation, &row.row.parent_lease, &row.row.start,
                                &row.row.bytes, &row.row.role}) {
        *word = in.Word();
    }
    for (std::size_t left = in.Count(32); left > 0; --left) {
        Lease lease{};
        for (std::uint64_t *word : {&lease.start, &lease.bytes, &lease.id, &lease.kind}) {
            *word = in.Word();
        }
        row.leases.push_back(lease);
    }
    for (std::size_t left = in.Count(96); left > 0 && in.ok; --left) {
        Kept         kept{};
        LeaseRecord &record = kept.record;
        record.owner = GetPointer(in);
        record.backing = GetPointer(in);
        record.type = GetPointer(in);
        for (std::uint64_t *word : {&record.generation, &record.backing_generation, &record.allocation, &record.start, &record.bytes, &record.id}) {
            *word = in.Word();
        }
        const std::uint64_t has = in.Word();
        record.has_text = (has & 1) != 0;
        loaded.push_back((has & 2) != 0);
        kept.in_play = (has & 4) != 0;
        kept.text = in.Text();
        kept.parts = in.Text();
        kept.value = in.Text();
        for (std::size_t more = in.Count(24); more > 0; --more) {
            LeaseNeed need{};
            need.owner = GetPointer(in);
            need.generation = in.Word();
            need.heap_block = in.Word();
            kept.needs.push_back(need);
        }
        row.records.push_back(std::move(kept));
    }
    return row;
}

} // namespace

struct coop::state::GiverRows { // CONST once read
    std::vector<OwnRow> rows;
};

std::shared_ptr<const coop::state::GiverRows> coop::state::GiverRowsOf(SideReader in) {
    auto giver = std::make_shared<GiverRows>();
    for (std::size_t left = in.Count(112); left > 0 && in.ok; --left) {
        std::vector<bool> loaded;
        giver->rows.push_back(GetRow(in, loaded));
        giver->rows.back().loaded = std::move(loaded);
    }
    return in.ok ? giver : nullptr;
}

void coop::state::GiverArenaPlaces(const GiverRows &giver, std::vector<std::uint64_t> &heads, std::vector<Stretch> &memory) {
    for (const OwnRow &row : giver.rows) {
        heads.push_back(At(row.row.owner));
        if (row.row.bytes != 0) {
            memory.emplace_back(row.row.start, row.row.bytes);
        }
    }
}

namespace {

// This copy's own record that stands for the one named, of those it has now; or the same of those it holds. None: null.
const Kept *OwnLoaded(const std::vector<OwnRow> &here, const Kept &named) {
    const auto  row = std::lower_bound(here.begin(), here.end(), At(named.record.backing), [](const OwnRow &r, std::uint64_t owner) { return At(r.row.owner) < owner; });
    const Kept *own = row != here.end() && row->row.owner == named.record.backing ? StandsFor(row->records, named) : nullptr;
    if (own == nullptr || !Same(*own, named)) {
        for (const OwnRow &held : g_held) {
            const auto same = std::find_if(held.records.begin(), held.records.end(), [&](const Kept &kept) { return kept.loaded && Same(kept, named); });
            if (same != held.records.end()) {
                return &*same;
            }
        }
    }
    return own;
}

// ---- values made in play (s8-one-way-in) ----
// A record the game stores in play (an effect's copy of a body: effscript.cpp:5803, CCharacter2::Copy character.cpp:2734) is of this
// copy's play alone: a copy that comes back has none the same. Its value is places and numbers of the world and of the register, both
// the giver's after the put, so it goes beside the set as its fields (CoopValueFields: the game's own unit names them) and is made
// again there. Two of a character's are the process's own objects, never fields: its model (model_context) is taken from this copy's
// same record of the body it was copied from, the giver naming it; its clone inputs likewise when another record holds the same.
struct ValueKind {
    CoopValueWalk walk;
    const char   *name;
};
struct Values {
    std::mutex                                        lock;
    std::map<const void *, ValueKind>                      kinds;   // by the register's type word, told at its Store
    std::set<std::pair<std::uint64_t, std::uint64_t>> in_play; // arena, number: stored while no load ran
    std::size_t                                       prune_at = 4096;
};
Values g_values; // LOCAL, lifetime: process. Under its lock: written by the Stores' seam on any thread, read by a take and a put.

std::optional<ValueKind> KindOf(const void *type) {
    const std::lock_guard lock(g_values.lock);
    const auto            kind = g_values.kinds.find(type);
    return kind != g_values.kinds.end() ? std::optional<ValueKind>(kind->second) : std::nullopt;
}

struct BufferWords { // a dc2::memory::ArenaBuffer as plain words
    const void    *owner, *backing;
    std::uint64_t  owner_generation, backing_generation, allocation;
    unsigned char *data;
    std::size_t    size;
};
static_assert(sizeof(BufferWords) == sizeof(dc2::memory::ArenaBuffer) && std::is_trivially_copyable_v<dc2::memory::ArenaBuffer>);
struct HandleWords {
    const void   *owner;
    std::uint64_t resource;
};
static_assert(sizeof(HandleWords) == sizeof(dc2::memory::ArenaResource) && std::is_trivially_copyable_v<dc2::memory::ArenaResource>);
struct LifetimeWords {
    const void   *owner;
    std::uint64_t generation, heap_block;
};
static_assert(sizeof(LifetimeWords) == sizeof(dc2::memory::ArenaLifetime) && std::is_trivially_copyable_v<dc2::memory::ArenaLifetime>);

// A frame name binding's fields are its own (mdslist.hpp, friend FrameGraph); an explicit instantiation may name them.
template <typename Tag, auto Member>
struct Opens {
    friend constexpr auto MemberOf(Tag) {
        return Member;
    }
};
struct BindFrame {};
struct BindObject {};
struct BindNamePointer {};
struct BindNameStorage {};
struct BindName {};
constexpr auto MemberOf(BindFrame);
constexpr auto MemberOf(BindObject);
constexpr auto MemberOf(BindNamePointer);
constexpr auto MemberOf(BindNameStorage);
constexpr auto MemberOf(BindName);
template struct Opens<BindFrame, &dc2::world::FrameNameBinding::frame>;
template struct Opens<BindObject, &dc2::world::FrameNameBinding::object>;
template struct Opens<BindNamePointer, &dc2::world::FrameNameBinding::name_pointer>;
template struct Opens<BindNameStorage, &dc2::world::FrameNameBinding::name_storage>;
template struct Opens<BindName, &dc2::world::FrameNameBinding::name>;

void BindingFields(CoopValueFields &f, dc2::world::FrameNameBinding &binding) {
    CoopValuePlace(f, binding.*MemberOf(BindFrame{}));
    f.Buffer(binding.*MemberOf(BindObject{}));
    CoopValuePlace(f, binding.*MemberOf(BindNamePointer{}));
    f.Buffer(binding.*MemberOf(BindNameStorage{}));
    f.Name(binding.*MemberOf(BindName{}));
}

// ... and a map piece's view (mapparts.hpp): its frame graph is one handle, the graph's record.
struct PieceNode {};
struct PieceObject {};
struct PieceMaterials {};
struct PieceCount {};
struct PieceGraph {};
constexpr auto MemberOf(PieceNode);
constexpr auto MemberOf(PieceObject);
constexpr auto MemberOf(PieceMaterials);
constexpr auto MemberOf(PieceCount);
constexpr auto MemberOf(PieceGraph);
template struct Opens<PieceNode, &dc2::world::PieceView::node_storage>;
template struct Opens<PieceObject, &dc2::world::PieceView::piece_storage>;
template struct Opens<PieceMaterials, &dc2::world::PieceView::material_storage>;
template struct Opens<PieceCount, &dc2::world::PieceView::material_count>;
template struct Opens<PieceGraph, &dc2::world::PieceView::frame_graph>;
static_assert(sizeof(dc2::world::PieceView) == 3 * sizeof(BufferWords) + 8 + sizeof(HandleWords)); // (a field the port adds stops the build here)
static_assert(sizeof(dc2::world::FrameGraph) == sizeof(HandleWords) && std::is_trivially_copyable_v<dc2::world::FrameGraph>);

void PieceFields(CoopValueFields &f, dc2::world::PieceView &piece) {
    f.Buffer(piece.*MemberOf(PieceNode{}));
    f.Buffer(piece.*MemberOf(PieceObject{}));
    f.Buffer(piece.*MemberOf(PieceMaterials{}));
    CoopValueWord(f, piece.*MemberOf(PieceCount{}));
    auto &graph = piece.*MemberOf(PieceGraph{});
    auto  handle = std::bit_cast<dc2::memory::ArenaResource>(graph);
    f.Handle(handle);
    if (f.Reading()) {
        graph = std::bit_cast<dc2::world::FrameGraph>(handle);
    }
}

using Number = std::pair<std::uint64_t, std::uint64_t>; // an arena, a record's number

// Shared values' tags beside a record: its fields follow; named by a record the arriver has the same of; by none; null; by an earlier record's.
enum : std::uint64_t { kFields = 0, kSameRecord = 1, kNoRecord = 2, kNull = 3, kEarlier = 4 };

std::shared_ptr<const void> SharedField(const ResourceState &state, int field) {
    return field == 0 ? state.model_context : std::shared_ptr<const void>(state.clone_inputs);
}

// Whether a body is a copy of another (CCharacter2::Copy, character.cpp:2744), not one read from its files.
bool IsCopy(const ResourceState &state) {
    return std::any_of(state.producers.begin(), state.producers.end(), [](const auto &producer) { return producer.channel == dc2::character::ResourceChannel::Copy; });
}

// The giver's: a value made in play written as its fields.
class ValueOut final : public CoopValueFields {
public:
    ValueOut(SideWriter &out, const std::vector<OwnRow> &rows, std::map<const void *, Number> &earlier, Number now) : out_(out), rows_(rows), earlier_(earlier), now_(now) {}
    bool Reading() const override {
        return false;
    }
    void Word(std::uint64_t &word) override {
        out_.Word(word);
    }
    void Place(void *&place) override {
        out_.Word(At(place));
    }
    void Buffer(dc2::memory::ArenaBuffer &buffer) override {
        const auto w = std::bit_cast<BufferWords>(buffer);
        for (const std::uint64_t word : {At(w.owner), At(w.backing), w.owner_generation, w.backing_generation, w.allocation, At(w.data), std::uint64_t{w.size}}) {
            out_.Word(word);
        }
    }
    void Handle(dc2::memory::ArenaResource &handle) override {
        const auto w = std::bit_cast<HandleWords>(handle);
        out_.Word(At(w.owner));
        out_.Word(w.resource);
    }
    void Lifetime(dc2::memory::ArenaLifetime &lifetime) override {
        const auto w = std::bit_cast<LifetimeWords>(lifetime);
        out_.Word(At(w.owner));
        out_.Word(w.generation);
        out_.Word(w.heap_block);
    }
    void Name(std::optional<std::string> &name) override {
        out_.Word(name ? 1 : 0);
        out_.Text(name ? *name : std::string());
    }
    void Binding(dc2::world::FrameNameBinding &binding) override {
        BindingFields(*this, binding);
    }
    void Piece(dc2::world::PieceView &piece) override {
        PieceFields(*this, piece);
    }
    std::size_t Count(std::size_t count) override {
        out_.Word(count);
        return count;
    }
    // The same object in a body the arriver has the same of (load_record.hpp NamesModelOf), else in a record written before, else its fields.
    bool Shared(int field, std::shared_ptr<const void> &value) override {
        if (!value) {
            out_.Word(kNull);
            return true;
        }
        std::optional<Number> body;
        for (const OwnRow &row : rows_) {
            for (const Kept &kept : row.records) {
                if (!kept.loaded || kept.record.type != ResourceType() || SharedField(*static_cast<const ResourceState *>(kept.loaded.get()), field) != value) {
                    continue;
                }
                const auto names = coop::state::NamesModelOf(kept.in_play, IsCopy(*static_cast<const ResourceState *>(kept.loaded.get())));
                if (names == coop::state::NamesModel::kYes || (names == coop::state::NamesModel::kIfNoLoaded && !body)) {
                    body = Number{At(row.row.owner), kept.record.id};
                }
                if (names == coop::state::NamesModel::kYes) {
                    return NamedBody(*body);
                }
            }
        }
        if (body && *body != now_) { // (an original is never its own answer: where it is not, its fields could not name its model)
            return NamedBody(*body);
        }
        if (const auto before = earlier_.find(value.get()); before != earlier_.end() && field == 1) {
            out_.Word(kEarlier);
            out_.Word(before->second.first);
            out_.Word(before->second.second);
            return true;
        }
        if (field == 0) { // (a model is never its fields: the body it was copied from has changed it since)
            out_.Word(kNoRecord);
            return true;
        }
        out_.Word(kFields);
        earlier_.emplace(value.get(), now_);
        return false;
    }

private:
    bool NamedBody(const Number &body) {
        out_.Word(kSameRecord);
        out_.Word(body.first);
        out_.Word(body.second);
        return true;
    }

    SideWriter                     &out_;
    const std::vector<OwnRow>      &rows_;
    std::map<const void *, Number> &earlier_;
    Number                          now_;
};

// The arriver's: a value read back, every place and number checked against the giver's rows and the set before it is made.
class ValueIn final : public CoopValueFields {
public:
    ValueIn(SideReader &in, const SetRanges &set, const std::vector<OwnRow> &rows, const std::vector<OwnRow> &here, const std::map<Number, std::shared_ptr<const void>> &made)
        : in_(in), set_(set), rows_(rows), here_(here), made_(made) {}
    std::string          why;   // (the first fault; none: empty)
    std::set<Number>     named; // the records its handles name, and one before it whose value it shares
    std::vector<std::uint64_t> places; // the places it holds: its own, its buffers', its lifetimes' heap blocks
    bool Reading() const override {
        return true;
    }
    void Word(std::uint64_t &word) override {
        word = in_.Word();
    }
    void Place(void *&place) override {
        const std::uint64_t at = in_.Word();
        Fault(at != 0 && !set_.Holds(at), "a place outside the set");
        Leads(at);
        place = reinterpret_cast<void *>(static_cast<std::uintptr_t>(at));
    }
    void Buffer(dc2::memory::ArenaBuffer &buffer) override {
        BufferWords w{};
        w.owner = Pointer();
        w.backing = Pointer();
        w.owner_generation = in_.Word();
        w.backing_generation = in_.Word();
        w.allocation = in_.Word();
        w.data = static_cast<unsigned char *>(const_cast<void *>(Pointer()));
        w.size = in_.Word();
        const OwnRow *const owner = RowOf(w.owner), *const backing = RowOf(w.backing);
        if (w.owner == nullptr && w.backing == nullptr) {
            Fault(w.data != nullptr || w.size != 0 || w.allocation != 0, "a buffer of no arena with a place");
        } else if (owner == nullptr || backing == nullptr || w.owner_generation > owner->row.generation || w.backing_generation > backing->row.generation ||
                   w.allocation >= backing->row.next_lease) {
            Fault(true, "a buffer's arena or number not the giver's");
        } else if (w.size != 0) {
            const auto lease = std::find_if(backing->leases.begin(), backing->leases.end(), [&](const Lease &l) { return l.id == w.allocation; });
            const bool in    = lease != backing->leases.end() ? At(w.data) >= lease->start && w.size <= lease->bytes && At(w.data) - lease->start <= lease->bytes - w.size
                                                              : set_.Holds(At(w.data)) && set_.Holds(At(w.data) + w.size - 1);
            Fault(!in, "a buffer outside its allocation");
        }
        Leads(At(w.data));
        Leads(backing, w.allocation);
        buffer = std::bit_cast<dc2::memory::ArenaBuffer>(w);
    }
    void Handle(dc2::memory::ArenaResource &handle) override {
        HandleWords w{Pointer(), in_.Word()};
        if (w.owner != nullptr || w.resource != 0) {
            const OwnRow *const row = RowOf(w.owner);
            Fault(row == nullptr || w.resource >= row->row.next_text, "a handle's arena or number not the giver's");
            named.emplace(At(w.owner), w.resource);
        }
        handle = std::bit_cast<dc2::memory::ArenaResource>(w);
    }
    void Lifetime(dc2::memory::ArenaLifetime &lifetime) override {
        LifetimeWords w{Pointer(), in_.Word(), in_.Word()};
        const OwnRow *const row = RowOf(w.owner);
        Fault(w.owner != nullptr && (row == nullptr || w.generation > row->row.generation), "a lifetime's arena or turn not the giver's");
        Leads(row, w.heap_block);
        lifetime = std::bit_cast<dc2::memory::ArenaLifetime>(w);
    }
    void Name(std::optional<std::string> &name) override {
        const std::uint64_t has = in_.Word();
        std::string         text = in_.Text();
        Fault(has > 1 || (has == 0 && !text.empty()) || text.size() > 4096, "a name malformed");
        name = has == 1 ? std::optional<std::string>(std::move(text)) : std::nullopt;
    }
    void Binding(dc2::world::FrameNameBinding &binding) override {
        BindingFields(*this, binding);
    }
    void Piece(dc2::world::PieceView &piece) override {
        PieceFields(*this, piece);
        const int  count = piece.*MemberOf(PieceCount{});
        const auto held = std::bit_cast<BufferWords>(piece.*MemberOf(PieceMaterials{})).size;
        Fault(count < 0 || static_cast<std::size_t>(count) > held / sizeof(PieceMaterial), "a piece of more materials than its table holds");
    }
    std::size_t Count(std::size_t) override {
        return in_.Count(8);
    }
    bool Shared(int field, std::shared_ptr<const void> &value) override {
        const std::uint64_t tag = in_.Word();
        if (tag == kFields && field == 1) {
            return false;
        }
        value = nullptr;
        if (tag == kSameRecord) {
            const Number       number{in_.Word(), in_.Word()};
            const Kept *const  giver = GiverRecord(number);
            const Kept *const  own = giver != nullptr ? OwnLoaded(here_, *giver) : nullptr;
            Fault(own == nullptr || own->record.type != ResourceType() || !own->loaded, field == 0 ? "the body its model is of is not here" : "the body its clone inputs are of is not here");
            if (why.empty()) {
                value = SharedField(*static_cast<const ResourceState *>(own->loaded.get()), field);
            }
        } else if (tag == kEarlier) {
            const Number number{in_.Word(), in_.Word()};
            const auto   before = made_.find(number);
            Fault(before == made_.end() || field != 1, "a value named by a record not made before it");
            named.insert(number);
            if (why.empty()) {
                value = SharedField(*static_cast<const ResourceState *>(before->second.get()), field);
            }
        } else {
            Fault(tag != kNull, tag == kNoRecord ? "its model is no loaded body's now" : "a shared value malformed");
        }
        return true;
    }

private:
    void Fault(bool fault, const char *what) {
        if ((fault || !in_.ok) && why.empty()) {
            why = in_.ok ? what : "cut short";
        }
    }
    void Leads(std::uint64_t place) {
        if (place != 0) {
            places.push_back(place);
        }
    }
    void Leads(const OwnRow *row, std::uint64_t allocation) {
        for (std::size_t i = 0; row != nullptr && allocation != 0 && i < row->leases.size(); ++i) {
            if (row->leases[i].id == allocation) {
                Leads(row->leases[i].start);
            }
        }
    }
    const void *Pointer() {
        return reinterpret_cast<const void *>(static_cast<std::uintptr_t>(in_.Word()));
    }
    const OwnRow *RowOf(const void *arena) const {
        const auto row = std::find_if(rows_.begin(), rows_.end(), [&](const OwnRow &r) { return r.row.owner == arena; });
        return arena != nullptr && row != rows_.end() ? &*row : nullptr;
    }
    const Kept *GiverRecord(const Number &number) const {
        const OwnRow *const row = RowOf(reinterpret_cast<const void *>(static_cast<std::uintptr_t>(number.first)));
        for (std::size_t i = 0; row != nullptr && i < row->records.size(); ++i) {
            if (row->records[i].record.id == number.second && row->loaded[i]) {
                return &row->records[i];
            }
        }
        return nullptr;
    }

    SideReader                                         &in_;
    const SetRanges                                    &set_;
    const std::vector<OwnRow>                          &rows_;
    const std::vector<OwnRow>                          &here_;
    const std::map<Number, std::shared_ptr<const void>> &made_;
};

// A row's record by its number. The port keeps them in the order of their numbers, but for a thing it only retains (number 0, put last:
// mg_memory.cpp Retain): one not found by that order is looked for among all.
Kept *RecordOf(OwnRow &row, std::uint64_t id) {
    auto at = std::lower_bound(row.records.begin(), row.records.end(), id, [](const Kept &kept, std::uint64_t number) { return kept.record.id < number; });
    if (at == row.records.end() || at->record.id != id) {
        at = std::find_if(row.records.begin(), row.records.end(), [&](const Kept &kept) { return kept.record.id == id; });
    }
    return at != row.records.end() ? &*at : nullptr;
}

// The take's: which of its loaded records were made in play, and these written as their fields.
void MarkMadeInPlay(std::vector<OwnRow> &rows) {
    {
        const std::lock_guard lock(g_values.lock);
        std::erase_if(g_values.in_play, [&](const Number &number) { // (each marks its record; of the set's arenas, those gone are forgotten)
            const auto row = std::lower_bound(rows.begin(), rows.end(), number.first, [](const OwnRow &r, std::uint64_t owner) { return At(r.row.owner) < owner; });
            if (row == rows.end() || At(row->row.owner) != number.first) {
                return false;
            }
            Kept *const record = RecordOf(*row, number.second);
            if (record != nullptr) {
                record->in_play = true;
            }
            return record == nullptr;
        });
    }
    std::map<const void *, Number> earlier;
    for (OwnRow &row : rows) {
        for (Kept &kept : row.records) {
            const std::optional<ValueKind> kind = kept.in_play && kept.loaded ? KindOf(kept.record.type) : std::nullopt;
            if (!kind) {
                continue;
            }
            std::vector<unsigned char>  bytes;
            SideWriter                  out{bytes};
            ValueOut                    fields(out, rows, earlier, {At(row.row.owner), kept.record.id});
            std::shared_ptr<const void> value = kept.loaded;
            kind->walk(fields, value);
            kept.value.assign(bytes.begin(), bytes.end());
        }
    }
}

// What the port keeps across a load (its whole account: "what the port keeps across a load" below).
thread_local bool     g_held_dead = false; // LOCAL, lifetime: process. An arena's turn was set at a begin and nothing allocated since: the game's thread's own, so no other runs its routines.
// (never destroyed, as g_load below: the game's static arenas end after our statics, and their end asks the begin's seam)
[[clang::no_destroy]] std::set<const void *> g_turns_set; // LOCAL, lifetime: process. Under g_turns_lock: arenas whose turn co-op set since the pictures were last ended.
[[clang::no_destroy]] std::set<const void *> g_models_turns; // LOCAL, lifetime: process. As above: since the scene's lists of models were last ended.
std::mutex            g_turns_lock;       // LOCAL, lifetime: process. Taken inside the register's lock and g_load_lock; nothing is taken inside it.

void TurnSet(const void *arena) {
    const std::lock_guard lock(g_turns_lock);
    g_turns_set.insert(arena);
    g_models_turns.insert(arena);
}

#include "arena_turns.ipp"

} // namespace

// This exe's own words outside the set that hold a handle of a turn: its arena, then a number `named` says yes to (straight after, or past a second word of the arena).
template <typename Named>
static std::set<std::uint64_t> OwnWordsNaming(const coop::state::SetRanges &set, const Turns &turns, Named named) {
    std::set<std::uint64_t> found;
    for (std::uint64_t page = 0; page + 4096 <= coop::state::ImageBytes(); page += 4096) {
        if (!coop::state::ImageWritable(page, 4096)) {
            continue;
        }
        for (std::uint64_t at = coop::state::ImageBase() + page, end = at + 4096 - 24; at <= end; at += 8) {
            std::uint64_t words[3];
            std::memcpy(words, reinterpret_cast<const void *>(static_cast<std::uintptr_t>(at)), sizeof words);
            const auto turn = turns.arenas.find(reinterpret_cast<const void *>(static_cast<std::uintptr_t>(words[0])));
            if (turn == turns.arenas.end() || set.Holds(at)) {
                continue;
            }
            if (named(turn->second, words[1]) || (words[1] == words[0] && named(turn->second, words[2]))) {
                found.insert(at);
            }
        }
    }
    return found;
}

static std::atomic<bool> g_look_after{false}; // LOCAL, lifetime: process. Whether a row listens here (TurnsLookedAfter).

void coop::state::TurnsLookedAfter(bool on) {
    g_look_after = on;
}

struct coop::state::LeasesPlan {
    std::vector<OwnRow> rows;  // the giver's, each record with the loaded thing it gets here
    Turns               turns; // the numbers this copy takes first (ArenaTurnsTake)
    struct StandIn {
        std::size_t   row; // in rows
        std::uint64_t id;
        Kept          own; // this copy's parts record that stands for it
    };
    std::vector<StandIn> stand_ins;
};

namespace {

// The loaded things of the whole register, each with its kind.
class LoadedThings final : public coop::state::LeaseReader {
public:
    std::vector<std::pair<std::shared_ptr<const void>, const void *>> things;
    void Row(const LeaseRow &) override {}
    void Room(std::size_t, std::size_t records) override {
        if (things.capacity() - things.size() < records) {
            things.reserve(std::max(things.size() + records, 2 * things.capacity()));
        }
    }
    void One(const Lease &) override {}
    void Record(const LeaseRecord &record) override {
        if (*record.loaded) {
            things.emplace_back(*record.loaded, record.type);
        }
    }
    void Need(const LeaseNeed &) override {}
};

// The turns of the set's arenas.
class TurnsNow final : public coop::state::LeaseReader {
public:
    explicit TurnsNow(const SetRanges &set) : set_(set) {}
    std::map<const void *, std::uint64_t> turns;
    void Row(const LeaseRow &row) override {
        if (set_.Holds(row.owner)) {
            turns.emplace(row.owner, row.generation);
        }
    }
    void Room(std::size_t, std::size_t) override {}
    void One(const Lease &) override {}
    void Record(const LeaseRecord &) override {}
    void Need(const LeaseNeed &) override {}

private:
    const SetRanges &set_;
};

} // namespace

void coop::state::ArenaTurnsTake(const SetRanges &set, const LeasesPlan &plan) {
    coop::state::PartsMs ms;
    const Turns         &turns = plan.turns;
    if (turns.arenas.empty()) {
        return;
    }
    // Begun more often here than there: the giver's number was a turn's here before, now dead, and what still names that one would pass for alive. So
    // would, at a later load, what names one between the two: the counts go on from the giver's, and give those out again.
    const auto                    dead = [](const ArenaTurn &turn, std::uint64_t number) { return turn.to <= number && number < turn.from; };
    const std::set<std::uint64_t> dead_before = g_look_after ? OwnWordsNaming(set, turns, dead) : std::set<std::uint64_t>();
    ms.Done("look before");
    TurnFields                    fields(turns);
    LoadedThings                  all; // (an arena outside the set may keep a thing that names one of these)
    coop::state::ReadLeases(all);
    for (const auto &[thing, type] : all.things) {
        fields.Walk(thing, type);
    }
    for (const OwnRow &row : g_held) {
        for (const Kept &kept : row.records) {
            fields.Walk(kept.loaded, kept.record.type);
        }
    }
    ms.Done("things");
    const int in_things = fields.changed;
    TurnRegister(turns);
    CoopTurnMotions(fields);
    CoopTurnAnimations(fields);
    CoopTurnPictures(fields);
    for (sndPortInfo &port : PortInfo) { // (no sound is in the state, so a bank stays this copy's)
        for (sndBankInfo &bank : port.bank) {
            fields.Buffer(bank.se_storage);
            fields.Buffer(bank.sq_name_storage);
            fields.Buffer(bank.seseq_storage);
        }
    }
    ms.Done("register and port");
    InitFileCache({}, FILE_CACHE_NONE); // (its files are read again)
    ms.Done("file cache");
    std::size_t allocations = 0, records = 0, more_here = 0, said = 0;
    std::string which; // (the first 16, for the rows)
    for (const auto &[arena, turn] : turns.arenas) {
        if (++said <= 16) {
            char one[80];
            std::snprintf(one, sizeof one, " 0x%llx from %llu to %llu", static_cast<unsigned long long>(At(arena)), static_cast<unsigned long long>(turn.from),
                          static_cast<unsigned long long>(turn.to));
            which += one;
        }
        more_here += turn.to < turn.from ? 1 : 0;
        allocations += turn.allocations.size();
        records += turn.records.size();
    }
    for (OwnRow &row : g_held) {
        std::erase_if(row.records, [&](const Kept &kept) { // (a record lies in its backing's row)
            const auto turn = turns.arenas.find(kept.record.backing);
            return turn != turns.arenas.end() && !turn->second.records.contains(kept.record.id);
        });
        for (Kept &kept : row.records) {
            TurnKept(turns, kept.record.backing, kept);
        }
    }
    {
        const std::lock_guard lock(g_values.lock);
        std::set<Number>      in_play;
        for (const Number &number : g_values.in_play) {
            if (const std::uint64_t id = turns.Record(reinterpret_cast<const void *>(static_cast<std::uintptr_t>(number.first)), number.second); id != 0) {
                in_play.emplace(number.first, id);
            }
        }
        g_values.in_play = std::move(in_play);
    }
    coop::LogLine("state: the giver's numbers taken for %zu arenas alike but for them: %zu allocations, %zu records, %zu begun more often here, %d handles in loaded things, "
                  "%d outside the state:%s", turns.arenas.size(), allocations, records, more_here, in_things, fields.changed - in_things, which.c_str());
    coop::LogLine("state: numbers taken by parts: %s", ms.Said().c_str());
    if (!g_look_after) {
        return;
    }
    // What still names an old turn, or a dead one whose number is given out again: a place this list has not.
    std::set<std::uint64_t> left = OwnWordsNaming(set, turns, [](const ArenaTurn &turn, std::uint64_t number) { return number == turn.from; });
    for (const std::uint64_t at : OwnWordsNaming(set, turns, dead)) {
        if (dead_before.contains(at)) {
            left.insert(at);
        }
    }
    coop::LogLine("state: old numbers left in this exe's own words after the take: %zu, the first at +0x%llx", left.size(),
                  static_cast<unsigned long long>(left.empty() ? 0 : *left.begin() - ImageBase()));
}

// Some 6,000 to 9,000 loaded records in the kept logs, on the giver's frame (s9-giver-words-ahead): the bytes' room is made once, and the rows
// themselves are what is held.
std::size_t coop::state::ArenaLeasesTake(const SetRanges &set, SideWriter &out) {
    std::vector<OwnRow> rows = Rows(set);
    MarkMadeInPlay(rows);
    std::size_t bytes = sizeof(std::uint64_t), records = 0;
    for (const OwnRow &row : rows) {
        bytes += RowBytes(row);
        records += row.records.size();
    }
    out.out.reserve(out.out.size() + bytes);
    out.Word(rows.size());
    for (const OwnRow &row : rows) {
        PutRow(out, row);
    }
    std::swap(rows, g_held); // (the last take's end here)
    return records;
}

std::vector<coop::state::LeaseSum> coop::state::SnapshotLeases(const std::vector<Region> &regions) {
    std::vector<LeaseSum> sums;
    for (const OwnRow &row : Rows(SetRanges(regions))) {
        std::vector<unsigned char> bytes;
        SideWriter                 out{bytes};
        PutRow(out, row);
        std::uint64_t sum = 14695981039346656037u; // (FNV-1a)
        for (const unsigned char byte : bytes) {
            sum = (sum ^ byte) * 1099511628211u;
        }
        sums.push_back({row.row.owner, row.leases.size(), row.records.size(), sum});
    }
    return sums;
}

namespace {

// Of the giver's arenas, those with a loaded thing this copy has none like (`asked`): what only their own memory names is not asked for
// (reached.hpp). One with a live arena in its memory that is none of these counts as a place in use, and so does one past the bound (the
// giver's words, bounded in all: then none is told).
coop::state::ArenasTold AskedArenas(const std::vector<OwnRow> &giver, const std::set<Number> &asked) {
    coop::state::ArenasTold told;
    if (asked.empty()) {
        return told;
    }
    std::map<const void *, const OwnRow *> rows;
    for (const OwnRow &row : giver) {
        rows[row.row.owner] = &row;
    }
    const auto live = [&](const LeaseRow &row) { // (bound, and in its parent's turn: mg_memory.cpp StorageLiveLocked)
        const auto parent = rows.find(row.parent);
        return row.bound != 0 && (row.parent == nullptr || (parent != rows.end() && parent->second->row.generation == row.parent_generation));
    };
    std::vector<coop::state::ArenaAt> heads;
    for (const OwnRow &row : giver) {
        heads.push_back({At(row.row.owner), row.row.start, row.row.bytes, live(row.row)});
    }
    told.heads = coop::state::HeadsOf(heads, sizeof(mgCMemory));
    std::set<const void *> inside_all;
    for (const OwnRow &row : giver) {
        const auto first = asked.lower_bound({At(row.row.owner), 0});
        if (first != asked.end() && first->first == At(row.row.owner) && row.row.bytes != 0) {
            inside_all.insert(row.row.owner);
        }
    }
    for (bool dropped = true; dropped;) {
        dropped = false;
        for (const OwnRow &row : giver) {
            dropped = (row.row.parent != nullptr && live(row.row) && !row.leases.empty() && !inside_all.contains(row.row.owner) && inside_all.erase(row.row.parent) != 0) || dropped;
        }
    }
    std::uint64_t left = kMostInside;
    for (const OwnRow &row : giver) {
        if (!inside_all.contains(row.row.owner)) {
            continue;
        }
        const std::uint64_t      start = row.row.start, whole = row.row.bytes;
        coop::state::ArenaInside inside{At(row.row.owner), start, 0, {}, {}, whole};
        const auto               reaches = [&](const Lease &lease) { // (as far as anything lies: the rest is what older events left)
            if (lease.start >= start && lease.start - start < whole) {
                inside.bytes = std::max(inside.bytes, std::min(whole, lease.start - start + std::min(lease.bytes, whole)));
            }
        };
        for (const OwnRow &beside : giver) { // (another arena's allocation in this one's memory, a menu's: in use, for all that is known here)
            for (const Lease &lease : beside.leases) {
                if (lease.kind != kLeaseView && lease.start >= start && lease.start - start < whole && (lease.start != start || lease.bytes < whole) &&
                    !inside_all.contains(beside.row.owner) && live(beside.row)) {
                    inside.within.emplace_back(lease.start, lease.bytes);
                    reaches(lease);
                }
            }
        }
        for (const Lease &lease : row.leases) {
            if (lease.kind == kLeaseView) { // (a view of the rest, no allocation)
                continue;
            }
            coop::state::ArenaInside::Piece piece{lease.start, lease.bytes, lease.id, {}};
            for (const Kept &kept : row.records) {
                if (kept.record.allocation == lease.id && kept.record.backing == row.row.owner) {
                    piece.things.push_back(kept.record.id);
                }
            }
            reaches(lease);
            inside.pieces.push_back(std::move(piece));
        }
        if (inside.bytes > left) {
            return {};
        }
        left -= inside.bytes;
        std::sort(inside.pieces.begin(), inside.pieces.end(), [](const auto &a, const auto &b) { return a.start < b.start; });
        told.arenas.push_back(std::move(inside));
    }
    return told;
}

} // namespace

std::shared_ptr<coop::state::LeasesPlan> coop::state::ArenaLeasesCheck(const SetRanges &set, const GiverRows &giver, const BuiltAlike &alike, const HandleNames &names,
                                                                       std::vector<std::string> &refused, LeftOut &left_out) {
    coop::state::PartsMs ms;
    std::vector<OwnRow> here = Rows(set);
    ms.Done("rows here");
    const auto           plan = std::make_shared<LeasesPlan>();
    std::vector<OwnRow> &rows = plan->rows;
    rows = giver.rows;
    ms.Done("giver's rows");
    std::map<const void *, std::string> unalike;
    const Turns                        &turns = plan->turns = TurnsToTake(here, rows, {}, alike, unalike);
    for (OwnRow &row : here) {
        TurnRow(turns, row);
    }
    ms.Done("turns");
    const auto known = [&](std::uint64_t owner) { return std::any_of(rows.begin(), rows.end(), [&](const OwnRow &r) { return At(r.row.owner) == owner; }); };
    std::set<std::pair<std::uint64_t, std::uint64_t>> missing; // the giver's loaded records this copy has not the same of, by arena and number
    std::map<std::pair<std::uint64_t, std::uint64_t>, const Kept *> stands; // (of these, those one of its own stands for)
    std::map<Number, std::shared_ptr<const void>> made;        // made again from their fields (made in play: ValueIn)
    std::map<Number, std::string>                 faults;      // (of those whose fields did not make one: why)
    std::map<Number, coop::state::ValueLeads>     values;      // what each value made names, and the places it holds
    std::map<std::string, int>                    carried;     // by kind
    for (OwnRow &row : rows) {
        for (std::size_t i = 0; i < row.loaded.size(); ++i) {
            if (!row.loaded[i]) {
                continue;
            }
            const std::pair<std::uint64_t, std::uint64_t> number(At(row.row.owner), row.records[i].record.id);
            const Kept *const                             own = OwnLoaded(here, row.records[i]);
            // (a part taken up and another put down has a list of the same number and place with other pieces in it: the giver's fields, when they came, win)
            const std::optional<ValueKind> told = row.records[i].value.empty() ? std::nullopt : KindOf(row.records[i].record.type);
            if (own != nullptr && Same(*own, row.records[i]) && !(told && std::string_view(told->name) == "PieceBindings")) {
                row.records[i].loaded = own->loaded;
                continue;
            }
            if (Kept &giver = row.records[i]; !giver.value.empty()) { // (every field through the checked reader, and nothing written)
                const std::optional<ValueKind> kind = KindOf(giver.record.type);
                SideReader                bytes{reinterpret_cast<const unsigned char *>(giver.value.data()), giver.value.size()};
                ValueIn                   fields(bytes, set, rows, here, made);
                std::shared_ptr<const void> value;
                if (kind) {
                    kind->walk(fields, value);
                }
                if (kind && fields.why.empty() && bytes.ok && bytes.left == 0 && value) {
                    giver.loaded = made[number] = value;
                    values[number] = {std::move(fields.named), std::move(fields.places)};
                    ++carried[kind->name];
                    continue;
                }
                faults[number] = !kind ? "of a kind this copy never stored" : !fields.why.empty() ? fields.why : "its fields malformed";
            }
            missing.insert(number);
            if (own != nullptr && own->record.type == ResourceType()) { // (WithParts reads a character's parts record alone)
                stands[number] = own;
            }
        }
    }
    ms.Done("matched");
    // Which of them anything in use names: the values made too, since what a value nobody uses names is nobody's either. An arena is
    // asked of for what this copy has nothing like (a body's parts have their stand-ins).
    std::set<Number> apart = missing, unlike;
    for (const auto &[number, value] : made) {
        apart.insert(number);
    }
    std::copy_if(apart.begin(), apart.end(), std::inserter(unlike, unlike.end()), [&](const Number &number) { return !stands.contains(number); });
    ArenasTold       told = AskedArenas(rows, unlike);
    told.values = values; // (one in use leads on: reached.hpp)
    std::set<Number> named = apart.empty() ? apart : names(apart, told);
    if (told.arenas.empty()) { // (nothing told: a record any value names is named as by the set's bytes)
        for (const auto &[number, value] : values) {
            std::copy_if(value.handles.begin(), value.handles.end(), std::inserter(named, named.end()), [&](const Number &each) { return apart.contains(each); });
        }
    }
    if (!missing.empty() || !made.empty()) {
        const auto kinds = [&](const auto &which) { // by kind: how many
            std::map<std::string, int> count;
            for (const OwnRow &row : rows) {
                for (const Kept &kept : row.records) {
                    if (which(Number(At(row.row.owner), kept.record.id))) {
                        const std::optional<ValueKind> kind = KindOf(kept.record.type);
                        char                      type[24];
                        std::snprintf(type, sizeof type, "0x%llx", static_cast<unsigned long long>(At(kept.record.type)));
                        ++count[kind ? kind->name : type];
                    }
                }
            }
            std::string out;
            for (const auto &[name, n] : count) {
                out += (out.empty() ? "" : ", ") + std::to_string(n) + " " + name;
            }
            return out.empty() ? std::string("none") : out;
        };
        coop::LogLine("state: %zu of the giver's loaded records are not the same here (%zu a character's parts, its newest stands for them); %zu of these no handle of the state "
                      "names: left out (%s); %zu made in play made again from their fields (%s)\n", missing.size(), stands.size(),
                      static_cast<std::size_t>(std::count_if(missing.begin(), missing.end(), [&](const Number &n) { return !named.contains(n); })),
                      kinds([&](const Number &n) { return missing.contains(n) && !named.contains(n); }).c_str(), made.size(),
                      kinds([&](const Number &n) { return made.contains(n); }).c_str());
    }
    ms.Done("named");
    std::size_t played = 0; // of the refused, made in play
    std::set<const Kept *> given;
    for (OwnRow &row : rows) {
        for (std::size_t i = row.loaded.size(); i-- > 0;) {
            Kept &kept = row.records[i];
            if (!row.loaded[i] || kept.loaded) {
                continue;
            }
            if (!named.contains({At(row.row.owner), kept.record.id})) { // (no handle of the set names it: nobody can ask for it)
                row.records.erase(row.records.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            const auto own = stands.find({At(row.row.owner), kept.record.id});
            if (own != stands.end() && given.insert(own->second).second) { // (two the state names, one here: which is which is not guessed)
                kept.loaded = WithParts(*own->second, kept, known);
                plan->stand_ins.push_back({static_cast<std::size_t>(&row - rows.data()), kept.record.id, *own->second});
            }
            if (!kept.loaded) {
                played += kept.in_play ? 1 : 0;
                char       line[480];
                const auto row_here = std::find_if(here.begin(), here.end(), [&](const OwnRow &r) { return r.row.owner == kept.record.backing; });
                const Kept *lies = nullptr; // (what lies there on this copy: its numbers differ, or the thing does)
                for (std::size_t k = 0; row_here != here.end() && k < row_here->records.size(); ++k) {
                    const Kept &one = row_here->records[k];
                    lies = one.loaded && one.record.start == kept.record.start && one.record.type == kept.record.type ? &one : lies;
                }
                const auto number = [](std::uint64_t value) { return static_cast<unsigned long long>(value); };
                const auto fault = faults.find({At(row.row.owner), kept.record.id});
                std::snprintf(line, sizeof line, "%sloaded record %llu of type 0x%llx over %llu bytes at 0x%llx: not on this copy (arena 0x%llx turn %llu/%llu allocation %llu; here %s %llu turn %llu/%llu allocation %llu)%s%s",
                              kept.in_play ? "made in play: " : "", number(kept.record.id), number(At(kept.record.type)), number(kept.record.bytes), number(kept.record.start),
                              number(At(kept.record.backing)), number(kept.record.generation), number(kept.record.backing_generation), number(kept.record.allocation),
                              lies != nullptr ? "record" : "nothing", number(lies != nullptr ? lies->record.id : 0), number(lies != nullptr ? lies->record.generation : 0),
                              number(lies != nullptr ? lies->record.backing_generation : 0), number(lies != nullptr ? lies->record.allocation : 0),
                              fault != faults.end() ? ", its fields: " : "", fault != faults.end() ? fault->second.c_str() : "");
                refused.emplace_back(line);
            }
        }
    }
    left_out.made_in_play = played;
    left_out.idle = std::move(told.idle);
    for (const OwnRow &row : rows) { // (where things were made in play: a motion set there is of that play too)
        if (std::any_of(row.records.begin(), row.records.end(), [](const Kept &kept) { return kept.in_play; })) {
            for (const Lease &lease : row.leases) {
                if (lease.kind != kLeaseView) {
                    left_out.played.emplace_back(lease.start, lease.bytes);
                }
            }
        }
    }
    left_out.played = coop::state::Joined(std::move(left_out.played));
    ms.Done("left out");
    coop::LogLine("state: leases checked by parts: %s", ms.Said().c_str());
    return plan;
}

void coop::state::ArenaLeasesPut(const SetRanges &set, LeasesPlan &plan) {
    std::vector<OwnRow> &rows = plan.rows;
    TurnsNow             here(set);
    coop::state::ReadLeases(here);
    const auto known = [&](std::uint64_t owner) { return std::any_of(rows.begin(), rows.end(), [&](const OwnRow &r) { return At(r.row.owner) == owner; }); };
    for (const LeasesPlan::StandIn &one : plan.stand_ins) { // (made of this copy's again: its numbers are the giver's now)
        if (Kept *const kept = RecordOf(rows[one.row], one.id)) {
            kept->loaded = WithParts(one.own, *kept, known);
        }
    }
    {
        const std::lock_guard lock(g_values.lock); // (made in play on the giver's: so on this copy, for whoever it gives a set to)
        for (const OwnRow &row : rows) {
            for (const Kept &kept : row.records) {
                if (kept.in_play) {
                    g_values.in_play.emplace(At(row.row.owner), kept.record.id);
                }
            }
        }
    }
    for (const auto &[owner, turn] : here.turns) { // (an arena the giver's register has no row of: one as at its first use)
        if (!known(At(owner))) {
            LeaseRow none{};
            none.owner = owner;
            none.generation = none.next_lease = none.next_text = 1;
            WriteLeaseRow(none);
            TurnSet(owner);
        }
    }
    for (OwnRow &row : rows) {
        if (const auto was = here.turns.find(row.row.owner); was == here.turns.end() || was->second != row.row.generation) {
            TurnSet(row.row.owner);
        }
        WriteLeaseRow(row.row);
        for (const Lease &lease : row.leases) {
            WriteLease(row.row.owner, lease);
        }
        for (Kept &kept : row.records) {
            kept.record.text = kept.text;
            kept.record.loaded = &kept.loaded;
            WriteLeaseRecord(row.row.owner, kept.record);
            for (const LeaseNeed &need : kept.needs) {
                WriteLeaseNeed(row.row.owner, need);
            }
        }
    }
    LeasesChanged();
}

// ---- a body loaded as the giver's was (own_words.hpp GiverArenas) ----

struct coop::state::GiverArenas::Rows {
    std::shared_ptr<const GiverRows> giver;
    const std::vector<OwnRow>       &rows = giver->rows;
    HandleNames                     names;
    Turns                           turns; // the numbers this copy will take as the state goes in (TurnsUnlike)
    BuiltAlike                      alike; // whether it takes any (snapshot.hpp SnapshotApplyBytes)
    std::optional<std::set<Number>> named; // every loaded thing of the giver's its state names, by one walk at the first ask (Named)

    const std::set<Number> &Named() {
        if (!named) {
            std::set<Number> all;
            for (const OwnRow &row : rows) {
                for (std::size_t i = 0; i < row.records.size(); ++i) {
                    if (row.loaded[i]) {
                        all.emplace(At(row.row.owner), row.records[i].record.id);
                    }
                }
            }
            ArenasTold none;
            named = all.empty() ? all : names(all, none);
        }
        return *named;
    }
    const OwnRow *Find(const void *arena) const {
        const auto row = std::find_if(rows.begin(), rows.end(), [&](const OwnRow &r) { return r.row.owner == arena; });
        return row != rows.end() ? &*row : nullptr;
    }
};

coop::state::GiverArenas::GiverArenas(SideReader own, std::shared_ptr<const GiverRows> giver, HandleNames names, const BuiltAlike &alike)
    : rows_(new Rows{.giver = std::move(giver)}), textures_(TexturesOf(own)) {
    rows_->alike = alike;
    rows_->names = std::move(names);
}

coop::state::GiverArenas::~GiverArenas() = default;

namespace {

struct OneHead {
    const void *arena;
    bool        Holds(const void *head) const {
        return head == arena;
    }
};

OwnRow RowHere(const void *arena) {
    std::vector<OwnRow> rows = Rows(OneHead{arena});
    return rows.empty() ? OwnRow{} : std::move(rows.front());
}

// What most of the pairs say the giver's numbers are ahead by; none: no pair.
std::optional<std::uint64_t> Ahead(const std::map<std::uint64_t, int> &votes) {
    const auto most = std::max_element(votes.begin(), votes.end(), [](const auto &a, const auto &b) { return a.second < b.second; });
    return most != votes.end() ? std::optional<std::uint64_t>(most->first) : std::nullopt;
}

} // namespace

std::string coop::state::GiverArenas::Unlike(const void *arena) const {
    const OwnRow *const giver = rows_->Find(arena);
    if (giver == nullptr) {
        return {};
    }
    OwnRow                                                   here = RowHere(arena);
    TurnRow(rows_->turns, here);
    std::map<std::pair<std::uint64_t, std::uint64_t>, Kept> missing;
    std::set<std::pair<std::uint64_t, std::uint64_t>>       asked;
    for (std::size_t i = 0; i < giver->records.size(); ++i) {
        const Kept &wanted = giver->records[i];
        if (!wanted.value.empty()) {
            continue; // (made in play, with its fields: no load makes it, the state does, and says by name what it cannot. s10-return-rod-floor)
        }
        if (giver->loaded[i] && StandsFor(here.records, wanted) == nullptr) {
            asked.emplace(At(arena), wanted.record.id);
            missing.emplace(std::pair(At(arena), wanted.record.id), wanted);
        }
    }
    std::set<Number> named;
    if (!asked.empty()) {
        std::copy_if(asked.begin(), asked.end(), std::inserter(named, named.end()), [&](const Number &number) { return rows_->Named().contains(number); });
    }
    if (named.empty()) {
        return {};
    }
    const auto words = [](const Kept &kept) {
        const LeaseRecord &r = kept.record;
        std::string        out = "number " + std::to_string(r.id) + " allocation " + std::to_string(r.allocation) + " turn " + std::to_string(r.generation) + "/" +
                          std::to_string(r.backing_generation) + " " + std::to_string(r.bytes) + " bytes";
        for (const LeaseNeed &need : kept.needs) {
            char line[80];
            std::snprintf(line, sizeof line, " needs %llx:%llu:%llu", static_cast<unsigned long long>(At(need.owner)), static_cast<unsigned long long>(need.generation),
                          static_cast<unsigned long long>(need.heap_block));
            out += line;
        }
        return out;
    };
    const Kept &first = missing.at(*named.begin());
    const auto  there = std::find_if(here.records.begin(), here.records.end(), [&](const Kept &kept) { return kept.loaded && kept.record.start == first.record.start; });
    return std::to_string(named.size()) + " records, the first " + words(first) + ", here " + (there != here.records.end() ? words(*there) : std::string("none there"));
}

bool coop::state::GiverArenas::Meets(const void *arena) const {
    const OwnRow *const giver = rows_->Find(arena);
    return giver == nullptr || giver->row.generation == CountsOf(arena).generation || rows_->turns.arenas.contains(arena);
}

std::string coop::state::GiverArenas::TurnsUnlike(const std::vector<const void *> &bodies) const {
    struct AllHeads {
        std::set<const void *> arenas;
        bool                   Holds(const void *head) const {
            return arenas.contains(head);
        }
    } all;
    for (const OwnRow &row : rows_->rows) {
        all.arenas.insert(row.row.owner);
    }
    std::vector<OwnRow>                               here = ::Rows(all);
    std::map<const void *, std::string>               unalike;
    rows_->turns = TurnsToTake(here, rows_->rows, bodies, rows_->alike, unalike);
    for (OwnRow &row : here) {
        TurnRow(rows_->turns, row);
    }
    std::set<std::pair<std::uint64_t, std::uint64_t>> asked;
    std::string                                       turns;
    std::map<Number, std::string>                     lines; // (what is said of each, if it is refused)
    for (const OwnRow &row : rows_->rows) {
        const auto own = std::find_if(here.begin(), here.end(), [&](const OwnRow &r) { return r.row.owner == row.row.owner; });
        if (own == here.end() || own->row.generation == row.row.generation || std::find(bodies.begin(), bodies.end(), row.row.owner) != bodies.end()) {
            continue;
        }
        const std::size_t before = asked.size();
        for (std::size_t i = 0; i < row.records.size(); ++i) {
            if (row.loaded[i] && OwnLoaded(here, row.records[i]) == nullptr) {
                asked.emplace(At(row.row.owner), row.records[i].record.id);
                // (what lies at its place here: the own loaded records of its arena at that start, and of these at its bytes and type)
                const LeaseRecord &r = row.records[i].record;
                std::size_t        at_start = 0, at_place = 0;
                for (const OwnRow &mine : here) {
                    for (const Kept &kept : mine.records) {
                        if (kept.loaded && kept.record.backing == r.backing && kept.record.start == r.start) {
                            ++at_start;
                            at_place += kept.record.bytes == r.bytes && kept.record.type == r.type ? 1 : 0;
                        }
                    }
                }
                const auto n = [](std::uint64_t value) { return static_cast<unsigned long long>(value); };
                char       line[320];
                std::snprintf(line, sizeof line, "state: the giver's loaded record %llu of arena 0x%llx (allocation %llu, start 0x%llx, %llu bytes, type 0x%llx) has no "
                              "single own at its place: %zu own loaded there, %zu of its bytes and type", n(r.id), n(At(r.backing)), n(r.allocation),
                              n(r.start), n(r.bytes), n(At(r.type)), at_start, at_place);
                lines.emplace(Number(At(row.row.owner), r.id), line);
            }
        }
        if (asked.size() != before) {
            char line[160];
            std::snprintf(line, sizeof line, ", arena 0x%llx begun %llu times there and %llu here (%s)", static_cast<unsigned long long>(At(row.row.owner)),
                          static_cast<unsigned long long>(row.row.generation), static_cast<unsigned long long>(own->row.generation),
                          !rows_->alike.place ? "not one build of a place" : unalike.contains(row.row.owner) ? unalike.at(row.row.owner).c_str() : "alike");
            turns += line;
        }
    }
    std::size_t named = 0; // (of those in use: one made in play is asked for with the whole state, which a later one may have without it)
    if (!asked.empty()) {
        ArenasTold told = AskedArenas(rows_->rows, asked);
        for (const Number &number : rows_->names(asked, told)) {
            const OwnRow *const row = rows_->Find(reinterpret_cast<const void *>(static_cast<std::uintptr_t>(number.first)));
            const bool played = row != nullptr && std::any_of(row->records.begin(), row->records.end(), [&](const Kept &kept) { return kept.record.id == number.second && kept.in_play; });
            if (!played) {
                ++named;
                coop::LogLine("%s", lines[number].c_str());
            }
        }
    }
    return named == 0 ? std::string() : std::to_string(named) + " things of the place hold another turn's number" + turns;
}

// By the allocations and the loaded records that lie alike on both copies: the load gave them in one order, so the giver's numbers
// are ahead of this copy's by one amount; any that is not shows at Unlike after the next load.
coop::state::ArenaCounts coop::state::GiverArenas::AheadOf(const void *arena) const {
    const OwnRow *const giver = rows_->Find(arena);
    const OwnRow        here = RowHere(arena);
    if (giver == nullptr || here.row.owner == nullptr) {
        return {};
    }
    std::map<std::array<std::uint64_t, 3>, std::uint64_t> leases, records;
    for (const Lease &lease : here.leases) {
        leases[{lease.start, lease.bytes, lease.kind}] = lease.id;
    }
    for (const Kept &kept : here.records) {
        if (kept.loaded && kept.record.type != ResourceType()) { // (numbered by the giver's changes, not by a load)
            records[{kept.record.start, kept.record.bytes, At(kept.record.type)}] = kept.record.id;
        }
    }
    std::map<std::uint64_t, int> lease_votes, text_votes;
    for (const Lease &lease : giver->leases) {
        if (const auto own = leases.find({lease.start, lease.bytes, lease.kind}); own != leases.end()) {
            ++lease_votes[lease.id - own->second];
        }
    }
    for (std::size_t i = 0; i < giver->records.size(); ++i) {
        const LeaseRecord &record = giver->records[i].record;
        if (const auto own = records.find({record.start, record.bytes, At(record.type)}); giver->loaded[i] && own != records.end()) {
            ++text_votes[record.id - own->second];
        }
    }
    return {giver->row.generation - here.row.generation, Ahead(lease_votes).value_or(0), Ahead(text_votes).value_or(0)};
}

coop::state::ArenaCounts coop::state::CountsOf(const void *arena) {
    const LeaseRow row = RowHere(arena).row;
    return {row.generation, row.next_lease, row.next_text};
}

void coop::state::CountFrom(const void *arena, const ArenaCounts &counts) {
    LeaseRow row = RowHere(arena).row;
    if (row.owner == nullptr) {
        return;
    }
    row.generation = counts.generation;
    row.next_lease = counts.lease;
    row.next_text = counts.text;
    WriteLeaseRow(row);
    LeasesChanged();
}

namespace {

class Counted final : public coop::state::LeaseReader {
public:
    std::size_t   arenas = 0, allocations = 0, records = 0;
    std::uint64_t loaded = 0;

    void Row(const LeaseRow &) override {
        ++arenas;
    }
    void One(const Lease &) override {
        ++allocations;
    }
    void Record(const LeaseRecord &record) override {
        ++records;
        if (*record.loaded) { // (a sum: the register tells its rows in no order)
            loaded += (At(record.backing) ^ (record.id * 0x9e3779b97f4a7c15ull)) * 0x100000001b3ull;
        }
    }
    void Need(const LeaseNeed &) override {}
};

// ---- what the port keeps across a load (s9-old-holders) ----
// A handle of the port is an arena, its turn and an allocation's number: one made after co-op set the arena's turn back is, bit for bit,
// one of an earlier visit. So what the port's maps kept of an arena is ended as co-op sets its turn, as the port's own reset ended it:
// - the scripts (luau_runtime.cpp Instances) and the texture animations (mg_tanime.cpp) hold allocations. The reset emptied the arena, so
//   until the next allocation each of them is dead, and the game's own routines that drop the dead ones run there (EndHeldDead).
// - a character's pictures (model_assets.cpp character_images) hold a turn alone (mg_memory.cpp ArenaLifetime::Capture), live again as it
//   is set, and no routine of the game ends them by arena: the next one that reads that map ends them first (CoopSeamHeldImages).
// At a put the scripts' map is the giver's, put with the pages. An old animation that reads live there names the giver's own allocation.
// - the scene's lists of the model packs and picture files a map brought (mdslist.cpp CMdsListSet) hold a turn alone too. The game takes a map's
//   out by name as it lets the map go, while they are live; one left there reads live again, so the next load of that map finds its pack
//   "loaded" and leaves it out: a part of Palm Brinks came without its houses (s10-part-given). Ended at the first allocation, as the scripts.
// A lifetime that has a value and is never live: its arena is an address the register has no row of.
dc2::memory::ArenaLifetime EndedLifetime() {
    using Words = LifetimeWords;
    static constexpr char kNoArena = 0; // (its address alone is used)
    static_assert(sizeof(Words) == sizeof(dc2::memory::ArenaLifetime));
    return std::bit_cast<dc2::memory::ArenaLifetime>(Words{&kNoArena, 0, 0});
}

void EndHeldModels() {
    std::set<const void *> arenas;
    {
        const std::lock_guard lock(g_turns_lock);
        arenas.swap(g_models_turns);
    }
    CScene *const scene = GetMainScene();
    if (scene == nullptr) {
        return;
    }
    int        ended = 0;
    const auto end = [&](dc2::memory::ArenaLifetime &lifetime) {
        if (arenas.contains(std::bit_cast<LifetimeWords>(lifetime).owner)) { // (the arena is empty: whatever was of it is of an earlier turn)
            ended += lifetime.IsLive() ? 1 : 0;
            lifetime = EndedLifetime();
        }
    };
    for (CMdsList &list : scene->mds_list_set.mds_list) {
        end(list.resource_lifetime);
    }
    for (CIMGList &list : scene->mds_list_set.img_list) {
        end(list.resource_lifetime);
    }
    if (ended != 0) {
        coop::LogLine("arenas: %d model packs and picture files of an earlier visit read live: ended\n", ended);
    }
}

} // namespace

void CoopSeamArenaAllocates() {
    if (!g_held_dead) {
        return;
    }
    g_held_dead = false;
    const CRunScript asked;
    luau_runtime::Owns(&asked); // (any script asked after drops every one whose storage is dead: Instances; none asked drops none)
    for (int block = 0; block < mgTexManager.block_max; ++block) {
        mgTexManager.GetTextureBlock(block); // (lets a block's dead animation go: LiveAnimationBlock)
    }
    mgTexManager.GetTextureBlock(MG_TEXTURE_BLOCK_FIX);
    EndHeldModels();
}

void CoopSeamHeldImages(int (*end)(const void *arena, const dc2::memory::ArenaLifetime *ended)) {
    std::set<const void *> arenas;
    {
        const std::lock_guard lock(g_turns_lock);
        arenas.swap(g_turns_set);
    }
    if (arenas.empty()) {
        return;
    }
    const dc2::memory::ArenaLifetime ended = EndedLifetime();
    int                              live = 0;
    for (const void *arena : arenas) {
        live += end(arena, &ended);
    }
    coop::LogLine("arenas: %zu turns set, %d picture sets of an earlier visit read live, 0 kept", arenas.size(), live);
}

std::uint64_t coop::state::LoadedNow() {
    Counted counted;
    ReadLeases(counted);
    return counted.loaded;
}

std::string coop::state::RegisterTotals() {
    Counted counted;
    ReadLeases(counted);
    return std::to_string(counted.arenas) + "/" + std::to_string(counted.allocations) + "/" + std::to_string(counted.records);
}

// ---- a load's record (load_record.hpp, s9-return-in) ----

namespace {

struct LoadNoting {
    bool                                  on = false;
    int                                   depth = 0; // (a load inside a load is one load)
    coop::state::LoadRecord               noting;  // this load's, in the order of first begins
    std::map<std::uint64_t, std::size_t>  at;      // (an arena's place in it)
    std::map<std::uint64_t, coop::state::ArenaCounts> from;  // the group's record this load counts from (empty: its own history)
    std::set<std::uint64_t>               refused; // arenas of it refused at a begin
    coop::state::LoadCounted              counted;
    std::thread::id                       thread = std::this_thread::get_id(); // the game's: what the port keeps is read and ended there alone
};
// (the process starts in a load: MainLoop's first place has no load start before it, only the end: mainloop.cpp, recipe 1071)
// Never destroyed: ~mgCMemory (port/src/memory/mg_memory.cpp) resets its arena, so the game's static arenas, ending after our
// statics, ask CoopSeamArenaBegun; closed in this first load, a copy wrote there in a list that had ended (0xc0000374).
[[clang::no_destroy]] LoadNoting g_load{.on = true, .depth = 1}; // LOCAL, lifetime: process (made anew at each load start). Under g_load_lock: a begin may come on any thread that resets an arena.
std::mutex              g_load_lock; // LOCAL, lifetime: process. Taken inside the register's lock by the seam, alone elsewhere.
// What each arena counted on from at its last begin, in a load or in play (BegunInside).
[[clang::no_destroy]] std::map<const void *, coop::state::ArenaCounts> g_begun; // LOCAL, lifetime: process. Under g_load_lock, never destroyed, as g_load.
coop::state::LoadRecord g_record; // LOCAL, lifetime: process. Its loads' record, merged as each load ends (MergeLoadRecord), for the one sender.

} // namespace

bool coop::state::LoadRecordBegins() {
    const std::lock_guard lock(g_load_lock);
    if (g_load.depth > 0) {
        ++g_load.depth;
        return false;
    }
    g_load = {};
    g_load.on = true;
    g_load.depth = 1;
    return true;
}

void coop::state::LoadRecordCounts(const LoadRecord *from) {
    const std::lock_guard lock(g_load_lock);
    g_load.from.clear();
    if (g_load.on && from != nullptr) {
        for (const LoadCounts &one : from->arenas) {
            g_load.from[one.arena] = one.counts;
        }
    }
    TexturesNamed(g_load.on ? from : nullptr); // (its textures into the record's slots: own_textures.hpp, s9-texture-map-jump)
}

std::optional<coop::state::LoadCounted> coop::state::LoadRecordEnds(bool merges) {
    const std::lock_guard lock(g_load_lock);
    if (g_load.depth == 0 || --g_load.depth > 0) {
        return std::nullopt;
    }
    g_load.on = false;
    for (const auto &[arena, counts] : g_load.from) {
        g_load.counted.unbegun += g_load.at.contains(arena) ? 0 : 1;
    }
    g_load.counted.begun = g_load.noting.arenas.size();
    g_load.counted.refused = g_load.refused.size();
    TexturesNamed(nullptr);
    if (merges) {
        g_load.noting.textures = WorldTextureSlots(g_load.noting.pool); // (the place's textures as its load ends: own_textures.hpp)
        MergeLoadRecord(g_record, g_load.noting); // (one place is several load calls: the record is all of them, job 61876)
    }
    LoadCounted counted = std::move(g_load.counted);
    counted.arenas = std::move(g_load.noting.arenas);
    g_load = {};
    return counted;
}

std::optional<coop::state::LoadCounted> coop::state::LoadCountedFrom(const LoadRecord &from, const std::function<void()> &load) {
    if (!LoadRecordBegins()) {
        return LoadRecordEnds(false); // (the place's own load runs: its record would take these arenas; the inner end answers nothing)
    }
    LoadRecordCounts(&from);
    load();
    return LoadRecordEnds(false);
}

std::vector<coop::state::LoadCounts> coop::state::BegunInside(const void *own, const void *under) {
    class Bound final : public LeaseReader {
    public:
        std::vector<LeaseRow> rows;
        void                  Row(const LeaseRow &row) override {
            if (row.bound != 0) {
                rows.push_back(row);
            }
        }
        void One(const Lease &) override {}
        void Record(const LeaseRecord &) override {}
        void Need(const LeaseNeed &) override {}
    } bound;
    ReadLeases(bound); // (before g_load_lock, which the seam takes inside the register's)
    std::vector<LoadCounts> out;
    const std::lock_guard   lock(g_load_lock);
    for (const LeaseRow &row : bound.rows) {
        const bool inside = std::any_of(bound.rows.begin(), bound.rows.end(), [&](const LeaseRow &root) {
            return (root.owner == own || (root.owner == under && row.owner != under)) && row.start >= root.start && row.start - root.start < root.bytes;
        });
        if (inside) {
            const auto begun = g_begun.find(row.owner);
            out.push_back({At(row.owner), begun != g_begun.end() ? begun->second : ArenaCounts{1, 1, 1}}); // (bound once and never begun again: as at its first use)
        }
    }
    std::sort(out.begin(), out.end(), [](const LoadCounts &a, const LoadCounts &b) { return a.arena < b.arena; });
    return out;
}

const coop::state::LoadRecord &coop::state::OwnLoadRecord() {
    return g_record;
}

void coop::state::TakeLoadRecord(const LoadRecord &record) {
    ReplaceLoadRecord(g_record, record);
}

void CoopSeamArenaBegun(const void *arena, std::uint64_t *generation, std::uint64_t *next_lease, std::uint64_t *next_text) {
    using namespace coop::state;
    MainStackBegun(arena);
    const std::lock_guard lock(g_load_lock);
    if (!g_load.on) {
        g_begun[arena] = {*generation, *next_lease, *next_text};
        return;
    }
    const std::uint64_t at = At(arena);
    const auto          from = g_load.from.find(at);
    if (from != g_load.from.end()) {
        g_load.counted.ended += EndDeadBindingsLocked(arena, *generation); // (the dead lives bound in it: job 81740, arena_leases.hpp)
        const std::size_t naming = NamingLocked(arena, from->second.generation);
        const AtBegin     begin = std::this_thread::get_id() == g_load.thread ? CountsAtBegin(&from->second, naming) : AtBegin{std::nullopt, true};
        if (begin.set) {
            TurnSet(arena);
            g_held_dead = true;
            *generation = begin.set->generation;
            *next_lease = begin.set->lease;
            *next_text = begin.set->text;
            g_load.counted.set += g_load.at.contains(at) ? 0 : 1;
        } else if (begin.refused && g_load.refused.insert(at).second && g_load.refused.size() <= 4) { // (each refused arena said, up to 4)
            char line[120];
            std::snprintf(line, sizeof line, "%sarena 0x%llx turn %llu (own %llu, %zu naming it)", g_load.counted.first_refused.empty() ? "" : ", ",
                          static_cast<unsigned long long>(at), static_cast<unsigned long long>(from->second.generation),
                          static_cast<unsigned long long>(*generation), naming);
            g_load.counted.first_refused += line;
        }
    }
    const ArenaCounts now{*generation, *next_lease, *next_text};
    g_begun[arena] = now;
    if (const auto known = g_load.at.find(at); known != g_load.at.end()) {
        g_load.noting.arenas[known->second].counts = now; // (its last begin's numbers: what the place's things count from)
    } else {
        g_load.at.emplace(at, g_load.noting.arenas.size());
        g_load.noting.arenas.push_back({at, now});
    }
}

// ---- the Stores a play can make (coop_seam.hpp CoopValueWalkFor, s8-one-way-in) ----

void CoopSeamValueStored(const dc2::memory::ArenaResource &handle, CoopValueWalk walk, const char *kind) {
    const auto words = std::bit_cast<HandleWords>(handle);
    const void *const type = words.owner != nullptr ? coop::state::RecordType(words.owner, words.resource) : nullptr;
    if (type == nullptr) {
        return; // (none stored: a dead anchor)
    }
    bool in_load = false;
    {
        const std::lock_guard lock(g_load_lock);
        in_load = g_load.on;
    }
    bool prune = false;
    {
        const std::lock_guard lock(g_values.lock);
        g_values.kinds.try_emplace(type, ValueKind{walk, kind});
        if (coop::state::MadeInPlay(in_load, coop::state::BodyLoads())) {
            g_values.in_play.emplace(At(words.owner), words.resource);
            prune = g_values.in_play.size() > g_values.prune_at;
        }
    }
    if (prune) { // (a long play with no take: those whose records have gone)
        class Live final : public coop::state::LeaseReader {
        public:
            std::set<Number> numbers;
            void             Row(const LeaseRow &row) override {
                owner_ = At(row.owner);
            }
            void One(const Lease &) override {}
            void Record(const LeaseRecord &record) override {
                numbers.emplace(owner_, record.id);
            }
            void Need(const LeaseNeed &) override {}

        private:
            std::uint64_t owner_ = 0;
        } live;
        coop::state::ReadLeases(live);
        const std::lock_guard lock(g_values.lock);
        std::erase_if(g_values.in_play, [&](const Number &number) { return !live.numbers.contains(number); });
        g_values.prune_at = std::max<std::size_t>(4096, g_values.in_play.size() * 2);
    }
}