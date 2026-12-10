// pad_out.cpp: what each copy tells its controllers: each player's own rumble, its light, its button art (plan.md stage 11;
// s11-own-controllers). Jep, 2026-12-20.
// DC1's answer: coop_rumble.cpp, coop_lightbar.cpp, netplay.cpp GlyphPadTick (DCO-89, 277, 497, 499, 560, 612), ported:
// - Rumble. The game starts a motor in one place, CGamePad::SetVibration (a blow on a body, actionchara.cpp:3127-3141; a
//   fishing tug, fishing.cpp:2808-4150), on the pad its globals hold, and its controller thread steps and sends that one
//   pad's motors (CGamePad::Step: the DualSense's haptics or every open pad, pad_rumble.cpp). Every copy steps every
//   player's body, each in its own pass with its own GamePad__2 swapped in, so on main a body's blow wrote motors only the
//   holder's ever sent: the holder's blows shook every copy's pads, every other player's shook nobody. Now a motor started
//   while a player's values are in the game's pad (swap::Live: its pass, or the holder's outside one) is that player's,
//   in a CGamePad of its own here (LOCAL), started and stepped by the game's own SetVibration and Step (DC1 counted its own
//   timers, a copy of Step's rule: not here), and a copy sends only its own players' motors: one player on the copy (its
//   pads merged, pads.cpp) by the port's own send (every open pad, the haptics), more than one by each one's seat's pad.
//   Each copy's own Vibration option (the game's VibrationEnable from its save, mainloop.cpp:1828) still decides.
// - Light. The port lights no controller of its own (no InputSetLightbar call in port\src). While a session runs a copy's
//   pads show their player's colour (player_types.hpp kPlayerColours: pink, teal, yellow, green), the merged pads of a lone
//   player all of them; at the session's end each pad is given back what it showed before: SDL's own colour for its player
//   number (Kazarov sets the pad's player index to its slot, input.cpp:678; SDL keeps a colour once set, and Kazarov has no
//   way to unset one, so the colour is set: a hold, named in the ledger). DC1's low-life pulse and idle blue are not ported:
//   both were Chronicle's own light rule's, which DC2's port has none of.
// - Button art. Kazarov's InputPoll takes the art's make from the first pad it opened, and only that pad's press takes it
//   back from the keyboard (input.cpp:1073-1075, 1087). A copy's art now follows the pad it is played with: a lone player's
//   (pads merged) the pad last pressed, else its lowest seated player's seat (split panes choosing pads: s11-split-ring).
#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/view/game_api.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"

#include <array>
#include <cstdio>
#include <iterator>
#include <optional>

namespace coop {
namespace {

// LOCAL, lifetime: process (motors stop by their own timers; a session's end sends nobody's). Each player's own motors on this
// copy: a CGamePad of its own, its pad[0]'s motors started by the game's own SetVibration and stepped by its own Step.
struct OwnMotors {
    std::array<CGamePad, kMaxPlayers> pad{};
    std::array<InputRumble, kMaxPlayers> now{}; // what its last Step left to send
};
OwnMotors g_motors;

// LOCAL, lifetime: process. What this copy last sent and lit, for its log line at each change, and the pads it lit (given back
// at the session's end); the art's pad (a lone player's: the one last pressed).
struct PadsTold {
    int                                 sender = -2; // the player whose motors went out (0: the game pad's, -1: none)
    InputRumble                         sent{};
    int                                 to = -2; // the pad they went to (-1: every open pad)
    std::array<int, kInputPadCount>     lit{};   // the player whose colour a pad shows (0: what it showed before)
    int                                 art = 0;
    int                                 art_said = -1;
};
PadsTold g_told;

// The pad a seated player of this copy plays (its seat), or nothing past the pads Kazarov opens.
std::optional<int> SeatPad(PlayerNo player) {
    const std::optional<Seat> &seat = OwnRow(player).seat;
    if (!seat || seat->pad_index() >= kInputPadCount) {
        return std::nullopt;
    }
    return seat->pad_index();
}

// This copy's lowest seated player in the session.
std::optional<PlayerNo> FirstSeated() {
    for (PlayerNo player : AllPlayers()) {
        if (roster::In(player) && OwnRow(player).seat) {
            return player;
        }
    }
    return std::nullopt;
}

// Whose values the game's pad holds now: a pass's player, or the holder's between passes (one at most).
std::optional<PlayerNo> PadPlayer() {
    if (!roster::LowestIn() || !swap::Has(&GamePad__2)) {
        return std::nullopt;
    }
    for (PlayerNo player : AllPlayers()) {
        if (swap::Live(player)) {
            return player;
        }
    }
    return std::nullopt;
}

bool Equal(InputRumble a, InputRumble b) {
    return a.small_motor == b.small_motor && a.large_motor == b.large_motor;
}

void SaySent(int sender, InputRumble sent, int to) {
    if (sender == g_told.sender && Equal(sent, g_told.sent) && to == g_told.to) {
        return;
    }
    g_told.sender = sender;
    g_told.sent = sent;
    g_told.to = to;
    char where[24];
    std::snprintf(where, sizeof where, to < 0 ? "every pad" : "pad %d", to);
    if (sender == 0) {
        LogLine("pad-out: rumble: the game pad's motors (%d %d) to %s\n", sent.small_motor ? 1 : 0, int{sent.large_motor}, where);
    } else if (sender < 0) {
        LogLine("pad-out: rumble: nobody's motors (0 0) to %s\n", where);
    } else {
        LogLine("pad-out: rumble: player %d's motors (%d %d) to %s\n", sender, sent.small_motor ? 1 : 0, int{sent.large_motor}, where);
    }
}

// SDL's own lightbar colour for a pad's player index (SDL3 SDL_hidapi_ps4.c and SDL_hidapi_ps5.c SetLedsForPlayerIndex: blue, red,
// green, pink, orange, teal, white): what a PlayStation pad shows before anyone sets a colour (Kazarov's player index: its slot).
constexpr PlayerRgb kSdlColours[] = {{0x00, 0x00, 0x40}, {0x40, 0x00, 0x00}, {0x00, 0x40, 0x00}, {0x20, 0x00, 0x20},
                                     {0x20, 0x10, 0x00}, {0x00, 0x10, 0x10}, {0x10, 0x10, 0x10}};
PlayerRgb SdlOwnColour(int pad) {
    return kSdlColours[static_cast<unsigned>(pad) % std::size(kSdlColours)];
}

void Light(int pad, int player) {
    if (g_told.lit[pad] == player) {
        return;
    }
    g_told.lit[pad] = player;
    const std::optional<PlayerNo> number = PlayerNo::FromNumber(player);
    const PlayerRgb colour = number ? PlayerColour(*number) : SdlOwnColour(pad);
    InputSetLightbar(pad, colour.r, colour.g, colour.b);
    if (number) {
        LogLine("pad-out: light: pad %d shows player %d's colour %s (%d %d %d)\n", pad, player, PlayerColourName(*number), colour.r, colour.g, colour.b);
    } else {
        LogLine("pad-out: light: pad %d given back its own (%d %d %d)\n", pad, colour.r, colour.g, colour.b);
    }
}

// Each pad of this copy: its seated player's colour while a session runs (every pad a lone player's), else what it showed before.
// Twin pad-out-game: no pad is lit.
void Lights(bool merged) {
    if (SwitchOn(TestSwitch::kPadOutGame)) {
        return;
    }
    std::array<int, kInputPadCount> want{};
    if (roster::LowestIn()) {
        for (PlayerNo player : AllPlayers()) {
            const std::optional<int> pad = roster::In(player) ? SeatPad(player) : std::nullopt;
            if (!pad) {
                continue;
            }
            if (merged) {
                if (want[0] == 0) {
                    want.fill(player.number());
                }
            } else {
                want[*pad] = player.number();
            }
        }
    }
    for (int pad = 0; pad < kInputPadCount; ++pad) {
        if (want[pad] != 0 || g_told.lit[pad] != 0) {
            Light(pad, want[pad]);
        }
    }
}

} // namespace
} // namespace coop

using namespace coop;

// A motor the game starts on its pad is the player's whose values the pad holds now: started on that player's own motors too,
// by the game's own rule (its small motor on or off, this copy's Vibration option). Co-op's own pads are left alone here.
// Twin pad-out-game: nothing noted (the game pad's motors alone, sent as the plain game).
void CoopSeamPadVibration(CGamePad *pad, int motor, int strength, int duration) {
    if (pad != &GamePad__2 || SwitchOn(TestSwitch::kPadOutGame)) {
        return;
    }
    if (const std::optional<PlayerNo> player = PadPlayer()) {
        CGamePad &own = g_motors.pad[player->row()];
        own.vibration_enabled = pad->vibration_enabled;
        own.SetVibration(motor, strength, duration);
    }
}

// The controller thread's step of the game's pad: every player's own motors stepped by the game's own Step (whose send comes
// back here: kept, not sent), then this copy's players' motors to their own pads. Nobody in: the plain game's send.
void CoopSeamPadMotors(CGamePad *pad, int elapsed, bool small, std::uint8_t large, void (*port_send)(bool, std::uint8_t)) {
    for (CGamePad &own : g_motors.pad) {
        if (pad == &own) {
            g_motors.now[&own - g_motors.pad.data()] = InputRumble{small, large};
            return;
        }
    }
    const bool merged = !PadsHandedOut();
    Lights(merged);
    if (!roster::LowestIn() || SwitchOn(TestSwitch::kPadOutGame)) {
        if (roster::LowestIn()) {
            SaySent(0, InputRumble{small, large}, -1);
        }
        port_send(small, large);
        return;
    }
    for (CGamePad &own : g_motors.pad) {
        own.Step(elapsed);
    }
    const std::optional<PlayerNo> first = FirstSeated();
    if (merged) {
        const InputRumble mine = first ? g_motors.now[first->row()] : InputRumble{};
        SaySent(first ? first->number() : -1, mine, -1);
        port_send(mine.small_motor, mine.large_motor);
        return;
    }
    port_send(false, 0); // (the port's own send stops every pad and the haptics: each seat's pad is told its own below)
    std::array<bool, kInputPadCount> told{};
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<int> seat = roster::In(player) ? SeatPad(player) : std::nullopt) {
            told[*seat] = true;
            InputSetRumble(*seat, g_motors.now[player.row()]);
            if (first && player == *first) {
                SaySent(player.number(), g_motors.now[player.row()], *seat);
            }
        }
    }
    for (int seat = 0; seat < kInputPadCount; ++seat) {
        if (!told[seat]) {
            InputSetRumble(seat, InputRumble{});
        }
    }
}

// The button art follows the pad this copy is played with: a lone player's (merged) the pad last pressed, else the lowest seated
// player's seat. Twin pad-out-game: the first pad opened, as the plain port.
void CoopSeamPadDevice(int pad, SDL_Gamepad *gamepad, const InputPadState &state, InputGlyphFamily *family, void *pad_type,
                       bool *last_keyboard) {
    if (SwitchOn(TestSwitch::kPadOutGame) || gamepad == nullptr) {
        return;
    }
    const bool pressed = state.buttons != 0; // (a button: a stick at rest is not exactly centred on every pad)
    int art = g_told.art;
    if (PadsHandedOut()) {
        const std::optional<PlayerNo> first = FirstSeated();
        const std::optional<int> seat = first ? SeatPad(*first) : std::nullopt;
        art = seat ? *seat : 0;
    } else if (pressed) {
        art = pad;
    }
    g_told.art = art;
    if (pad != art) {
        return;
    }
    *family = InputGlyphFamilyForGamepad(static_cast<int>(SDL_GetGamepadType(gamepad)), SDL_GetGamepadVendor(gamepad), SDL_GetGamepadProduct(gamepad));
    *static_cast<SDL_GamepadType *>(pad_type) = SDL_GetGamepadType(gamepad);
    if (pressed) {
        *last_keyboard = false;
    }
    if (g_told.art_said != art) {
        g_told.art_said = art;
        LogLine("pad-out: art: the button art follows pad %d (%s)\n", art, SDL_GetGamepadName(gamepad) ? SDL_GetGamepadName(gamepad) : "?");
    }
}
