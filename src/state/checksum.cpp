// checksum.cpp: the checksum's named parts (checksum.hpp). Jep, 2026-12-08.
#include "coop/core/zone.hpp"
#include "coop/state/checksum.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "coop/core/log_line.hpp"

namespace coop::state {
namespace {

struct Registered {
    const char *name;
    PlayerPart  part;
};
struct RegisteredWorld {
    const char *name;
    WorldPart   part;
};

// CONST: the parts are the code's own, each registered once by its module at its first use and the same on every copy of a
// build (never a fact of this copy: which parts exist is the build's). Closed once, as the link counts them, before its first frame (as the mods' door is shut).
struct Parts {
    std::vector<Registered>      player_parts;
    std::vector<RegisteredWorld> world_parts;
    bool                         counted = false;
};
Parts g_parts;

// CONST: what a fault of the parts runs, handed in at the copy's start (testhooks: it ends a row's copy; none in a player's). It changes nothing of the world.
void (*g_on_fault)() = nullptr;

// Whether a new part comes too late to be summed.
bool TooLate(const char *name) {
    if (g_parts.counted) {
        PartsFault(std::string("link: the checksum's part \"") + name + "\" comes after the link counted them: refused, not summed");
    }
    return g_parts.counted;
}

class Summing final : public Fields {
public:
    void Field(const char *, const void *data, std::size_t size) override {
        sum.Bytes(data, size);
    }
    Sum sum;
};

// The sum's walk that also holds what it sums (PartSumsHeld): the same bytes in the same order into the part's Sum.
class Holding final : public Fields {
public:
    explicit Holding(std::vector<unsigned char> &out) : out_(out) {}
    void Part(const char *name, int player) { // a player part's name is "<name> p<n>", as PartNames says it
        char        text[96];
        const int   n = player > 0 ? std::snprintf(text, sizeof text, "%s p%d", name, player) : std::snprintf(text, sizeof text, "%s", name);
        const auto  size = static_cast<std::uint16_t>(n > 0 ? std::min<int>(n, sizeof text - 1) : 0);
        Put(&size, sizeof size);
        Put(text, size);
        count_at_ = out_.size();
        count_ = 0;
        Put(&count_, sizeof count_);
        sum = Sum{};
    }
    void Field(const char *name, const void *data, std::size_t size) override {
        sum.Bytes(data, size);
        const auto          name_size = static_cast<std::uint16_t>(std::strlen(name));
        const auto          bytes = static_cast<std::uint32_t>(size);
        const std::uint8_t  held = size <= kHeldMostBytes ? 1 : 0;
        Put(&name_size, sizeof name_size);
        Put(name, name_size);
        Put(&bytes, sizeof bytes);
        Put(&held, sizeof held);
        if (held != 0) {
            Put(data, size);
        }
        ++count_;
        std::memcpy(out_.data() + count_at_, &count_, sizeof count_);
    }
    Sum sum;

private:
    void Put(const void *data, std::size_t size) {
        const auto *p = static_cast<const unsigned char *>(data);
        out_.insert(out_.end(), p, p + size);
    }
    std::vector<unsigned char> &out_;
    std::size_t                 count_at_ = 0;
    std::uint32_t               count_ = 0;
};

class Listing final : public Fields {
public:
    void Field(const char *name, const void *data, std::size_t size) override {
        Sum one;
        one.Bytes(data, size);
        fields.push_back({name, one.value()});
    }
    std::vector<FieldSum> fields;
};

} // namespace

void PartsCounted() {
    g_parts.counted = true;
}

void PartsFault(const std::string &line) {
    LogLine("%s\n", line.c_str());
    if (g_on_fault != nullptr) {
        g_on_fault();
    }
}

void OnPartsFault(void (*told)()) {
    g_on_fault = told;
}

void AddPlayerPart(const char *name, PlayerPart part) {
    for (const Registered &each : g_parts.player_parts) {
        if (std::strcmp(each.name, name) == 0) {
            return;
        }
    }
    if (!TooLate(name)) {
        g_parts.player_parts.push_back({name, part});
    }
}

std::vector<PartSum> PlayerPartSums() {
    std::vector<PartSum> out;
    for (const Registered &each : g_parts.player_parts) {
        for (PlayerNo player : AllPlayers()) {
            Summing summing;
            each.part(player, summing);
            out.push_back({each.name, player, summing.sum.value()});
        }
    }
    return out;
}

std::vector<FieldSum> PlayerFieldSums(const char *part, PlayerNo player) {
    for (const Registered &each : g_parts.player_parts) {
        if (std::strcmp(each.name, part) == 0) {
            Listing listing;
            each.part(player, listing);
            return listing.fields;
        }
    }
    return {};
}

} // namespace coop::state

namespace coop::state {

void AddWorldPart(const char *name, WorldPart part) {
    for (const RegisteredWorld &each : g_parts.world_parts) {
        if (std::strcmp(each.name, name) == 0) {
            return;
        }
    }
    if (!TooLate(name)) {
        g_parts.world_parts.push_back({name, part});
    }
}

std::vector<std::string> PartNames() {
    std::vector<std::string> names;
    for (const RegisteredWorld &each : g_parts.world_parts) {
        names.emplace_back(each.name);
    }
    for (const Registered &each : g_parts.player_parts) {
        for (PlayerNo player : AllPlayers()) {
            names.push_back(std::string(each.name) + " p" + std::to_string(player.number()));
        }
    }
    return names;
}

std::vector<std::uint64_t> PartSums() {
    std::vector<std::uint64_t> sums;
    for (const RegisteredWorld &each : g_parts.world_parts) {
        Summing summing;
        each.part(summing);
        sums.push_back(summing.sum.value());
    }
    for (const PartSum &part : PlayerPartSums()) {
        sums.push_back(part.sum);
    }
    return sums;
}

std::vector<std::uint64_t> PartSumsHeld(std::vector<unsigned char> &held) {
    COOP_ZONE("state: the step summed");
    held.clear(); // (its capacity kept: the desync files' ring hands each frame's buffer back, so no allocation once warm)
    Holding                    holding(held);
    std::vector<std::uint64_t> sums;
    for (const RegisteredWorld &each : g_parts.world_parts) {
        holding.Part(each.name, 0);
        each.part(holding);
        sums.push_back(holding.sum.value());
    }
    for (const Registered &each : g_parts.player_parts) {
        for (PlayerNo player : AllPlayers()) {
            holding.Part(each.name, player.number());
            each.part(player, holding);
            sums.push_back(holding.sum.value());
        }
    }
    return sums;
}

std::vector<FieldSum> WorldFieldSums(const char *part) {
    for (const RegisteredWorld &each : g_parts.world_parts) {
        if (std::strcmp(each.name, part) == 0) {
            Listing listing;
            each.part(listing);
            return listing.fields;
        }
    }
    return {};
}

bool VisitWorldPart(const char *part, Fields &fields) {
    for (const RegisteredWorld &each : g_parts.world_parts) {
        if (std::strcmp(each.name, part) == 0) {
            each.part(fields);
            return true;
        }
    }
    return false;
}

std::vector<PartField> AllFieldSums() {
    std::vector<PartField> out;
    for (const RegisteredWorld &each : g_parts.world_parts) {
        Listing listing;
        each.part(listing);
        for (const FieldSum &field : listing.fields) {
            out.push_back({each.name, field.field, field.sum});
        }
    }
    for (const Registered &each : g_parts.player_parts) {
        for (PlayerNo player : AllPlayers()) {
            Listing listing;
            each.part(player, listing);
            const std::string name = std::string(each.name) + " p" + std::to_string(player.number());
            for (const FieldSum &field : listing.fields) {
                out.push_back({name, field.field, field.sum});
            }
        }
    }
    return out;
}

} // namespace coop::state
