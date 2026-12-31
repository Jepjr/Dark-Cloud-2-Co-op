// members.cpp: one group's member table (members.hpp). Jep, 2026-12-09.
#include "coop/session/members.hpp"

#include <algorithm>
#include <cstdio>

#include "coop/core/log_line.hpp"

namespace coop::session {
namespace {

std::optional<PlayerNo> Lowest(wire::PlayerSet set) {
    for (PlayerNo player : AllPlayers()) {
        if (set.Has(player)) {
            return player;
        }
    }
    return std::nullopt;
}

// A leader no longer in hands the lead to the lowest player left; a group with players and no leader takes its lowest.
void SettleLead(Group &group) {
    if (!group.leader || !group.in.Has(*group.leader)) {
        group.leader = Lowest(group.in);
    }
}

// One command, judged by the table in force at the tick (`at`) and changing the table the tick's commands before it left
// (`next`).
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wswitch" // (no default: a kind added without its rule here does not build)
Refusal Take(const Group &at, Group &next, PlayerNo sender, const Command &command, Tick tick) {
    if (!at.in.Has(sender)) {
        return Refusal::kSenderOut;
    }
    if (tick < at.pads_from[sender.row()]) {
        return Refusal::kSenderArriving;
    }
    const bool leads = at.leader == sender;
    switch (command.kind()) {
        case CommandKind::kIn: {
            const std::optional<InCommand> in = AsIn(command);
            if (!in) {
                return Refusal::kFields;
            }
            if (!leads) {
                return Refusal::kNotLeader;
            }
            if (next.in.Has(in->player)) {
                return Refusal::kAlreadyIn;
            }
            if (in->pads_from <= tick) {
                return Refusal::kPadsTooSoon;
            }
            next.in = next.in.With(wire::PlayerSet::Of(in->player));
            next.pads_from[in->player.row()] = in->pads_from;
            SettleLead(next);
            return Refusal::kNone;
        }
        case CommandKind::kOut: {
            const std::optional<OutCommand> out = AsOut(command);
            if (!out) {
                return Refusal::kFields;
            }
            const bool own = out->player == sender && (out->why == OutWhy::kLeft || out->why == OutWhy::kParted || out->why == OutWhy::kEnded ||
                                                       out->why == OutWhy::kGaveUp);
            const bool gone = out->player != sender && (out->why == OutWhy::kDropped || out->why == OutWhy::kLeft || out->why == OutWhy::kEnded ||
                                                        out->why == OutWhy::kGaveUp); // (members.hpp)
            if (!leads && !own && !gone) {
                return Refusal::kNotLeader;
            }
            if (!next.in.Has(out->player)) {
                // (one in another place whose copy quit there, or that a cut copy names gone by the gone rule, Lockstep::Lost: its group's leader names it left, so every copy lets it go on one
                // tick; the table stays. One out on this same tick was named already)
                // (nor does it change for a friend who comes into the session in a place of its own: s8-drop-in)
                // (nor for one named gone whose copy lives after all: out as parted then, Lockstep::PartsAfter)
                const bool comes = out->why == OutWhy::kParted && (out->hero || out->lacks >= 0);
                if (leads && (out->why == OutWhy::kLeft || out->why == OutWhy::kDropped || comes) && !at.in.Has(out->player)) {
                    return Refusal::kNone;
                }
                return Refusal::kNotIn;
            }
            next.in = next.in.Without(wire::PlayerSet::Of(out->player));
            next.pads_from[out->player.row()] = 0;
            SettleLead(next);
            return Refusal::kNone;
        }
        case CommandKind::kLead: {
            const std::optional<LeadCommand> lead = AsLead(command);
            if (!lead) {
                return Refusal::kFields;
            }
            if (!leads) {
                return Refusal::kNotLeader;
            }
            if (!next.in.Has(lead->to)) {
                return Refusal::kNotIn;
            }
            next.leader = lead->to;
            return Refusal::kNone;
        }
        case CommandKind::kSetting: // the leader's change of a session setting (DC1 kCmdSetting: player 1's alone); the table stays
            if (!AsSetting(command)) {
                return Refusal::kFields;
            }
            return leads ? Refusal::kNone : Refusal::kNotLeader;
        case CommandKind::kWorld: // a world's words this group lacks, put in by any member that keeps them (DC1 QueuePut: on one tick, as any
                                  // command; twice is once by the group's table, core words_had.hpp); the table here stays
            return AsWorld(command) ? Refusal::kNone : Refusal::kFields;
        case CommandKind::kSeated: // a friend a lobby seated (newcomers.hpp): whoever leads takes it in; the table stays (a cut copy's has its old group in still)
            return AsSeated(command) ? Refusal::kNone : Refusal::kFields;
        case CommandKind::kOver: { // that lobby's word that a player's new copy asks: the leader's copy takes the earlier one out after it (Lockstep::NotComing)
            const std::optional<OverCommand> over = AsOver(command);
            return !over ? Refusal::kFields : next.in.Has(over->player) ? Refusal::kNone : Refusal::kNotIn;
        }
        case CommandKind::kRefresh:
        case CommandKind::kLoadout:
        case CommandKind::kActive:
        case CommandKind::kSkip:
        case CommandKind::kFishing:
        case CommandKind::kEyeEnd:
        case CommandKind::kShown:
        case CommandKind::kReady:
        case CommandKind::kMod:
        case CommandKind::kAct: // a player's own ask of the world: the sender in and counting is all it needs; the table stays
            return AsRefresh(command) || AsLoadout(command) || AsActive(command) || AsSkip(command) || AsAct(command) || AsFishing(command) ||
                           AsEyeEnd(command) || AsShown(command) || AsReady(command) || AsMod(command)
                       ? Refusal::kNone
                       : Refusal::kFields;
        case CommandKind::kCount: break;
    }
    return Refusal::kFields;
}
#pragma GCC diagnostic pop

// A command in words, for the log: "out player 2 (left)".
void Describe(const Command &command, char *text, std::size_t size) {
    if (const std::optional<InCommand> in = AsIn(command)) {
        std::snprintf(text, size, "in player %d (own input from tick %lld)", in->player.number(), static_cast<long long>(in->pads_from));
    } else if (const std::optional<OutCommand> out = AsOut(command)) {
        std::snprintf(text, size, "out player %d (%s%s)", out->player.number(), OutWhyName(out->why), out->hero ? ", new in the session" : "");
    } else if (const std::optional<LeadCommand> lead = AsLead(command)) {
        std::snprintf(text, size, "lead to player %d", lead->to.number());
    } else if (const std::optional<SeatedCommand> seated = AsSeated(command)) {
        std::snprintf(text, size, "player %d seated by its lobby (%u)", seated->player.number(), static_cast<unsigned>(seated->number));
    } else if (const std::optional<OverCommand> over = AsOver(command)) {
        std::snprintf(text, size, "player %d's copy is over: a new one asks for its seat", over->player.number());
    } else if (const std::optional<RefreshCommand> refresh = AsRefresh(command)) {
        std::snprintf(text, size, "refresh (x%d)", refresh->times);
    } else if (const std::optional<LoadoutCommand> loadout = AsLoadout(command)) {
        std::snprintf(text, size, "loadout slot %d", loadout->slot);
    } else if (const std::optional<ActiveCommand> active = AsActive(command)) {
        std::snprintf(text, size, "active hero %d", active->hero);
    } else if (AsSkip(command)) {
        std::snprintf(text, size, "skip the event");
    } else if (const std::optional<ActCommand> act = AsAct(command)) {
        static constexpr const char *kKinds[] = {"swap", "use", "exchange", "copy", "init", "delete", "take", "land", "trim", "aside", "spectrum", "build-up", "form", "class",
                                                     "class-reward", "class-item", "leave", "parts", "pay", "geostone", "parts-answer", "parts-paint", "seal", "rod-away",
                                                     "fish-put", "fish-taken", "fish-moved", "fish-fed", "fish-trained", "fish-hp", "fish-dead", "fish-bred", "fish-named",
                                                     "down-leave", "revive", "help", "ability", "idea", "invent", "make", "saved",
                                                     "item-give", "item-ask", "item-ask-back", "item-answer", "item-land", "item-back", "item-take", "item-revive", "rod-points", "event-menu", "again", "sort", "fuse", "boil", "name", "event-silent", "buy", "sell", "ridepod-voice", "photos-seen", "floor-pick", "house", "go-in", "editor", "quit-heard"};
        static_assert(sizeof kKinds / sizeof kKinds[0] == kActKinds, "a name for every act kind");
        std::snprintf(text, size, "act %s (%d:%d:%d, %d:%d:%d, %d:%d:%d) x%d", kKinds[act->kind], act->a.kind, act->a.no, act->a.hero, act->b.kind,
                      act->b.no, act->b.hero, act->c.kind, act->c.no, act->c.hero, act->quantity);
    } else if (const std::optional<FishingCommand> fishing = AsFishing(command)) {
        std::snprintf(text, size, "fishing pieces %d%s%s rod %d bait %d", fishing->pieces, fishing->fishing ? " (its end code)" : "",
                      fishing->reload ? " (reload)" : "", fishing->rod, fishing->bait);
    } else if (AsEyeEnd(command)) {
        std::snprintf(text, size, "end the eye view");
    } else if (const std::optional<ShownCommand> shown = AsShown(command)) {
        static constexpr const char *kStates[kShownStates] = {"revealing", "at a page's end", "read to its end"};
        std::snprintf(text, size, "shown window %u %s (page %d)", static_cast<unsigned>(shown->serial), kStates[shown->state], shown->page);
    } else if (const std::optional<ReadyCommand> ready = AsReady(command)) {
        static constexpr const char *kSays[] = {"yes", "no", "start now", "cancel", "swap"};
        static_assert(sizeof kSays / sizeof kSays[0] == static_cast<std::size_t>(ReadySay::kCount), "a name for every word");
        std::snprintf(text, size, "ready question %u: %s", static_cast<unsigned>(ready->number), kSays[static_cast<int>(ready->say)]);
    } else if (const std::optional<ModCommand> mod = AsMod(command)) {
        std::snprintf(text, size, "mod act %08x (%d bytes)", static_cast<unsigned>(mod->id), mod->size);
    } else if (const std::optional<SettingCommand> setting = AsSetting(command)) {
        std::snprintf(text, size, "setting %s to %d", SessionSettingName(setting->setting), setting->value);
    } else if (const std::optional<WorldCommand> world = AsWorld(command); world && world->thing) {
        std::snprintf(text, size, "player %d's world thing %u (say %d, town %d, id %016llx)", world->player.number(), static_cast<unsigned>(world->number),
                      static_cast<int>(world->thing->say), world->thing->town, static_cast<unsigned long long>(world->thing->id));
    } else if (world) {
        std::snprintf(text, size, "player %d's world words %u (%d, the first %s %d)", world->player.number(), static_cast<unsigned>(world->number),
                      world->count, WorldWhatName(world->words[0].what), world->words[0].index);
    } else {
        std::snprintf(text, size, "%s (bytes that do not read as one)", CommandKindName(command.kind()));
    }
}

} // namespace

const char *RefusalName(Refusal refusal) {
    switch (refusal) {
        case Refusal::kNone: return "taken";
        case Refusal::kSenderOut: return "the sender is not in the group";
        case Refusal::kSenderArriving: return "the sender's own input does not count yet";
        case Refusal::kNotLeader: return "the sender does not lead";
        case Refusal::kAlreadyIn: return "already in";
        case Refusal::kNotIn: return "not in";
        case Refusal::kPadsTooSoon: return "its own input would count before the tick after";
        case Refusal::kFields: return "its bytes do not read as its kind";
    }
    return "?";
}

bool TickCommands::Heard(PlayerNo sender, std::span<const Command> commands) {
    std::vector<Command> &list = lists_[sender.row()];
    if (heard_[sender.row()]) {
        if (std::equal(list.begin(), list.end(), commands.begin(), commands.end())) {
            return true;
        }
        coop::LogLine("session: commands: refused tick %lld: player %d's second list (%zu commands; %zu heard first)\n",
                      static_cast<long long>(tick_), sender.number(), commands.size(), list.size());
        return false;
    }
    list.assign(commands.begin(), commands.end());
    heard_[sender.row()] = true;
    return true;
}

std::vector<TickCommands::Entry> TickCommands::InOrder() const {
    std::vector<PlayerNo> senders;
    for (PlayerNo player : AllPlayers()) {
        if (heard_[player.row()]) {
            senders.push_back(player);
        }
    }
    std::vector<Entry> entries;
    for (PlayerNo sender : senders) {
        for (const Command &command : lists_[sender.row()]) {
            entries.push_back(Entry{sender, command});
        }
    }
    return entries;
}

Members::Members(PlayerNo first, Tick pads_from) : since_(0), applied_(-1) {
    now_.in = wire::PlayerSet::Of(first);
    now_.leader = first;
    now_.pads_from[first.row()] = pads_from;
}

Members::Members(wire::PlayerSet in, Tick from) : since_(from), applied_(from - 1) {
    now_.in = in;
    for (PlayerNo player : AllPlayers()) {
        now_.pads_from[player.row()] = in.Has(player) ? from : 0;
    }
    SettleLead(now_);
}

Members::Members(const Group &group, Tick from) : now_(group), since_(from), applied_(from - 1) {}

std::optional<Group> Members::At(Tick tick) const {
    if (tick >= since_) {
        return now_;
    }
    for (auto was = past_.rbegin(); was != past_.rend(); ++was) {
        if (tick >= was->since) {
            return was->group;
        }
    }
    return std::nullopt;
}

std::optional<Applied> Members::Apply(const TickCommands &heard) {
    const Tick tick = heard.tick();
    if (tick <= applied_) {
        coop::LogLine("session: members: refused tick %lld: the table has applied tick %lld\n", static_cast<long long>(tick),
                      static_cast<long long>(applied_));
        return std::nullopt;
    }
    applied_ = tick;
    const Group at = now_;
    Group       next = now_;
    Applied     applied{tick + 1, false, {}};
    for (const TickCommands::Entry &entry : heard.InOrder()) {
        const Refusal refusal = Take(at, next, entry.sender, entry.command, tick);
        applied.outcomes.push_back(Outcome{entry.sender, entry.command, refusal});
        char what[96];
        Describe(entry.command, what, sizeof what);
        coop::LogLine("session: members: tick %lld: player %d's %s%s%s\n", static_cast<long long>(tick), entry.sender.number(), what,
                      refusal == Refusal::kNone ? "" : ": refused, ", refusal == Refusal::kNone ? "" : RefusalName(refusal));
    }
    if (next != now_) {
        past_.push_back(Was{since_, now_});
        if (past_.size() > static_cast<std::size_t>(kKept)) {
            past_.erase(past_.begin());
        }
        now_ = next;
        since_ = tick + 1;
        applied.changed = true;
        if (now_.leader) {
            coop::LogLine("session: members: from tick %lld: players %02x in, player %d leads\n", static_cast<long long>(since_),
                          static_cast<unsigned>(now_.in.bits()), now_.leader->number());
        } else {
            coop::LogLine("session: members: from tick %lld: no player in\n", static_cast<long long>(since_));
        }
    }
    return applied;
}

} // namespace coop::session
