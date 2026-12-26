// players_effects.ipp: whose the effects made in a hero's name are, and where they fly (part of players_row.cpp, included in place: no unit of its
// own; debug\test\tests\test_hero_effects.py; s14-bullet-owner). Jep, 2026-12-25.
// DC2_ROW_TURN=<tick>:<player>:<degrees>;...   the player faces that many degrees from where player 1 faced at the first of these.
// DC2_ROW_EFFECTS=1: every tick on a floor
//   "row: hand <n> tick=<t> at=<x>,<z> yaw=<degrees>"                      each player: its "item" frame, as the thrown item's script reads it
//   "row: effect <kind> tick=<t> maker=<n, 0 nobody's> hit=<n> at=<x>,<z> target=<scene number, -1 none> no=<number>"   kind: item (a Final Bomb in a
//        hand or in the air), bomb (its blast), magic (Monica's bolt), glow (her charge); hit: whose hit it holds, 0 nobody's, -1 it holds none; no: its
//        number among those made in a hero's name, by which a script calls it (-1: it has none)
//   "row: bomb hits tick=<t> of=<n>,<n>,..."                                whose each blast's hit on the floor is ("-": there is none)
//   "row: magic left <n> tick=<t> now=<l> of=<l>"                          once: the durability of each player's second weapon (Monica's armband)
struct EffectsRowSay {
    bool                         read = false, say = false, left = false;
    std::optional<float>         facing;
    std::vector<LocalRow::Setup> turns;
};
// LOCAL, lifetime: process. The row's own bookkeeping.
EffectsRowSay g_effects_row;

constexpr int kFinalBomb = 391; // the item (thrown_item.luau)
constexpr char kBlast[] = "\x82\x65\x83\x7B\x83\x80\x82\x67";   // CONST. its blast's effect, final_bomb_hit
constexpr char kBlastHit[] = "\x82\x65\x83\x7B\x83\x80";        // CONST. ... and the name of that one's hit
constexpr char kGlow[] = "\x83\x82\x83j\x83J\x96\x82\x96@\x81|\x97\xAD\x82\xDF"; // CONST. Monica's charge, monica_magic_charge
constexpr const char *kMagic[] = {"\x83\x82\x83j\x83J\x96\x82\x96@\x81|\x89\xCE", "\x83\x82\x83j\x83J\x96\x82\x96@\x81|\x95X",
                                  "\x83\x82\x83j\x83J\x96\x82\x96@\x81|\x97\x8B", "\x83\x82\x83j\x83J\x96\x82\x96@\x81|\x95\x97"}; // CONST. Monica's four bolts

int HitOf(const CColPrim &prim) {
    const auto player = coop::PlayerAtSlot(prim.owner);
    return player ? player->number() : 0;
}

bool OfBase(const _EFF_SCRIPT &effect, const char *name) {
    const int  number = FxScriptMan->SearchBaseNo(const_cast<char *>(name));
    const auto base = std::ranges::find_if(FxScriptMan->base, [&](const EFF_SPT_BASE *one) { return one != nullptr && one->base_no == number; });
    return number >= 0 && base != std::end(FxScriptMan->base) && (*base)->texb == effect.texb;
}

const char *KindOf(const _EFF_SCRIPT &effect) {
    if (effect.user_id != 0) {
        return nullptr;
    }
    if (effect.value[0].i == 1 && effect.value[1].i == kFinalBomb) { // (as EntryThrowItem sets it)
        return "item";
    }
    if (OfBase(effect, kBlast)) {
        return "bomb";
    }
    if (effect.colprim == nullptr && OfBase(effect, kGlow)) {
        return "glow";
    }
    const bool magic = effect.colprim != nullptr && std::ranges::any_of(kMagic, [&](const char *name) { return OfBase(effect, name); });
    return magic ? "magic" : nullptr; // (a bolt's hit effect may lie in its block: it holds no hit)
}

int MakerNow(const _EFF_SCRIPT &effect) {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (coop::MadeBy(effect, player)) {
            return player.number();
        }
    }
    return 0;
}

void EffectsFrame(long long at, long long tick) {
    EffectsRowSay &row = g_effects_row;
    if (!row.read) {
        row.read = true;
        row.say = std::getenv("DC2_ROW_EFFECTS") != nullptr;
        row.turns = ReadSetups("DC2_ROW_TURN");
    }
    for (LocalRow::Setup &setup : row.turns) {
        const auto          player = coop::PlayerNo::FromNumber(setup.player);
        CActionChara *const body = player ? coop::BodyOf(*player) : nullptr;
        CActionChara *const first = coop::BodyOf(*coop::PlayerNo::FromNumber(1));
        if (setup.done || at < setup.tick || body == nullptr || first == nullptr) {
            continue;
        }
        setup.done = true;
        if (!row.facing) {
            float turn[4]{};
            first->GetRotation(turn);
            row.facing = turn[1];
        }
        body->SetRotation(0.0f, std::remainder(*row.facing + setup.value * 3.14159265f / 180.0f, 2.0f * 3.14159265f), 0.0f);
        Say("row: turned player " + std::to_string(setup.player) + " tick=" + std::to_string(tick));
    }
    if (!row.say || FxScriptMan == nullptr) {
        return;
    }
    char line[200];
    if (!row.left && at >= 30) {
        row.left = true;
        for (coop::PlayerNo player : coop::AllPlayers()) {
            if (coop::BodyOf(player) != nullptr && coop::BeginOwnPass(player)) {
                int left[2]{};
                GetBattleCharaInfo()->GetNowWhp(1, left);
                coop::EndOwnPass();
                Say("row: magic left " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " now=" + std::to_string(left[0]) + " of=" + std::to_string(left[1]));
            }
        }
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        CActionChara *const body = coop::BodyOf(player);
        char                name[] = "item";
        mgCFrame *const     hand = body != nullptr && body->GetFrame() != nullptr ? body->GetFrame()->SearchFrame(name) : nullptr;
        if (hand == nullptr) {
            continue;
        }
        float at_hand[4]{}, turn[4]{};
        hand->GetWorldPosition0(at_hand);
        body->GetRotation(turn);
        std::snprintf(line, sizeof line, "row: hand %d tick=%lld at=%.1f,%.1f yaw=%.1f", player.number(), tick, at_hand[0], at_hand[2], turn[1] * 180.0f / 3.14159265f);
        Say(line);
    }
    for (_EFF_SCRIPT *effect = FxScriptMan->head; effect != nullptr; effect = effect->next) {
        const char *const kind = KindOf(*effect);
        if (kind == nullptr) {
            continue;
        }
        float where[4]{};
        if (std::strcmp(kind, "magic") != 0 && effect->chara != nullptr) {
            effect->chara->GetPosition(where);
        } else if (effect->colprim != nullptr) {
            std::copy_n(effect->colprim->pos[0], 4, where);
        }
        const int hit = effect->colprim != nullptr && effect->colprim->active ? HitOf(*effect->colprim) : -1;
        std::snprintf(line, sizeof line, "row: effect %s tick=%lld maker=%d hit=%d at=%.1f,%.1f target=%d no=%d", kind, tick, MakerNow(*effect), hit, where[0], where[2],
                      static_cast<int>(effect->target_id), static_cast<int>(effect->slot));
        Say(line);
    }
    std::string of;
    for (const CColPrim &prim : ColPrimMan.prim) {
        if (prim.active && prim.param != nullptr && std::strcmp(prim.param->name, kBlastHit) == 0) {
            of += (of.empty() ? "" : ",") + std::to_string(HitOf(prim));
        }
    }
    Say("row: bomb hits tick=" + std::to_string(tick) + " of=" + (of.empty() ? "-" : of));
}
