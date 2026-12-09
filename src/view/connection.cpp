// connection.cpp: the host's Connection panel and its friend's code (connection.hpp). Jep, 2026-12-15.
#include "coop/view/connection.hpp"

#include <algorithm>

#include "coop/core/switches.hpp"
#include "coop/lobby/internet.hpp"
#include "coop/lobby/room.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"

namespace coop {
namespace {

// CONST. The panel's rows, and the frames a refused code's words stay (lobby_screen.cpp kNoteFrames: DC1's Note).
constexpr int kAddressRow = 0, kRefusedFrames = 180;

// LOCAL, lifetime: process (the screen resets it as it opens). The panel: open, its row; the texts link had read when this copy gave
// its own (-1: none given), and the frames the refusal's words still stay.
struct Panel {
    bool open = false;
    int  row = kAddressRow;
    long given_at = -1;
    int  refused_frames = 0;
};
Panel g_panel;

void Open(bool open) {
    g_panel.open = open;
    g_panel.row = kAddressRow;
    ui::Sound(ui::Se::Cursor);
}

} // namespace

bool ConnectionOffered() {
    return lobby::Room().role == lobby::RoomRole::kHost;
}

bool ConnectionOpen() {
    return g_panel.open;
}

int ConnectionRow() {
    return g_panel.row;
}

void ConnectionReset() {
    g_panel = Panel{};
}

ConnectionKey ConnectionKeys(int keys, int push) {
    if (!ConnectionOffered()) {
        return ConnectionKey::kNone;
    }
    if (push & MENU_PUSH_BUTTON_SELECT) {
        return ConnectionKey::kFriendCode;
    }
    if (!g_panel.open) {
        if (push & MENU_PUSH_BUTTON_TRIANGLE) {
            Open(true);
            return ConnectionKey::kTaken;
        }
        return ConnectionKey::kNone;
    }
    if (push & (MENU_PUSH_BUTTON_TRIANGLE | MENU_PUSH_BUTTON_CANCEL)) {
        Open(false);
    } else if (push & MENU_PUSH_BUTTON_DECIDE) {
        if (g_panel.row == kAddressRow) {
            lobby::ShowAddress(!lobby::AddressShown());
            ui::Sound(ui::Se::Decide);
        } else {
            ui::Sound(ui::Se::Refused); // (Steam: not built, as the title's Join > Steam)
        }
    } else if (const int move = (keys & MENU_SELECT_KEY_DOWN ? 1 : 0) - (keys & MENU_SELECT_KEY_UP ? 1 : 0); move != 0) {
        g_panel.row = (g_panel.row + move + kConnectionRows) % kConnectionRows;
        ui::Sound(ui::Se::Cursor);
    }
    return ConnectionKey::kTaken;
}

void FriendCodeGiven(const std::string &typed) {
    if (SwitchOn(TestSwitch::kFriendCodeDead)) {
        return; // (twin friend-code-dead: the entry is answered and nothing takes it)
    }
    g_panel.open = false; // (opened from the panel too: what came of the code stands in the window the panel writes in)
    g_panel.given_at = lobby::Internet().read;
    g_panel.refused_frames = 0;
    lobby::TakeFriendCode(typed);
}

bool ConnectionFrame() {
    g_panel.refused_frames = std::max(g_panel.refused_frames - 1, 0);
    const lobby::InternetNow &now = lobby::Internet();
    if (g_panel.given_at < 0 || now.read <= g_panel.given_at) {
        return false;
    }
    g_panel.given_at = -1;
    if (now.refused.empty()) {
        return false;
    }
    g_panel.refused_frames = kRefusedFrames;
    return true;
}

std::string ConnectionHeader() {
    return g_panel.open ? lobby::Internet().port_line : "Triangle: Connection   Select: Friend's code";
}

const char *ConnectionTab(int row) {
    return row == kAddressRow ? "IP address" : "Steam";
}

std::string ConnectionValue(int row) {
    if (row != kAddressRow) {
        return "Off (not set up)"; // (DC1 SteamValue's look for a game where Steam is not set up)
    }
    if (!lobby::AddressShown()) {
        return "Hidden";
    }
    std::string address = lobby::Internet().address;
    if (const std::size_t colon = address.rfind(':'); colon != std::string::npos) {
        address.replace(colon, 1, " : ");
    }
    return address.empty() ? "-" : address;
}

std::string ConnectionWords(const std::string &own) {
    if (!ConnectionOffered()) {
        return own;
    }
    const lobby::InternetNow &now = lobby::Internet();
    if (g_panel.open) {
        if (g_panel.row != kAddressRow) {
            return "Steam joins come later.";
        }
        return (now.port_can.empty() ? "" : now.port_can + "\n") + (lobby::AddressShown() ? "Cross: hide my IP address." : "Cross: show my IP address.");
    }
    if (g_panel.refused_frames > 0 && !now.refused.empty()) {
        return now.refused + "\n" + own;
    }
    const std::string at = lobby::FriendLine();
    if (at.empty()) {
        return own;
    }
    return "Friend's code " + at + "\n" +
           (!lobby::NoAnswerDue() ? own : "No answer yet. If this keeps up, forward UDP " + (now.port == 0 ? std::string("your port") : std::to_string(now.port)) + ".");
}

} // namespace coop
