// players_menus.ipp: the settings page, music, menu work and pad press lines (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
// The Co-op page of PC SETTINGS (test_coop_settings.py): what this copy's last frame of the open page drew, said when it
// changes: "row: settings tick=<t> frames=<f> coop=<0|1> lit=<tab> tabs=<n> size=<s> tab<i>=<words>@x,y,w,h ... row=<r>
// rows=<n> dims=<n> dim<i>=x,y,w,h ... number=<a / b> values=<v,v,v> refused=<n> game_row=<r> game_first=<f> help=<text>"
// (the page's own units, 512 by 480), and "row: coop settings tick=<t> force=<v,v,v> own=<v,v,v>" (in force, this copy's file).
// DC2_ROW_COOP_OWN=<copy>:<tick>:<trade><revive><transitions>[,<copy>:<tick>:...] (each 0 or 1; two at most): at that tick,
// that copy's own co-op file says so, written by no page (as a joiner's own file says what it says).
// DC2_ROW_SETTING=<tick>:<setting>:<value> (test_revive_afar.py): from that tick the copy that plays the session's leader changes that session setting (its
// SessionSettingName), as its page does (ChangeSessionSetting: its command); "row: setting tick=<t> <setting>=<value>" there.
struct OwnWrite {
    bool      done = true;
    long long tick = 0;
    char      flags[4]{};
};
// LOCAL, lifetime: process. The settings lines last said: the test's own.
struct SettingsSaid {
    std::string page, values;
    bool        own_read = false;
    OwnWrite    own[2];
    bool        changed = false; // (DC2_ROW_SETTING's change is asked)
};
SettingsSaid g_settings_said;

std::string Values(const coop::CoopSettings &settings) {
    return std::string(settings.trade_only_together ? "On" : "Off") + "," + (settings.revive_anywhere ? "On" : "Off") + "," +
           (settings.fast_transitions ? "Fast" : "Normal");
}

// The music row's line (DC2_ROW_MENU_WORK): the world's music on this copy and whether this copy plays a movie's sound.
void MusicLine(long long tick) {
    CScene *scene = GetMainScene();
    if (scene == nullptr || tick < 0) { // (a moment's frames before its first row tick: not the row's)
        return;
    }
    const CScene::BGM_INFO *bgm = scene->GetActiveBgmInfo();
    const bool pause = PortLoopNo == LOOP_DUNGEON && BattleAreaScene != nullptr && (BattleAreaScene->pause_flag & DNG_PAUSE_BATTLE_MUSIC) != 0;
    const bool movie = audio::DefaultMixer().IsPlaying(kMoviePortAudioPort);
    char       heard[16];
    std::snprintf(heard, sizeof heard, "%.3f", coop::HeardMusicScale());
    Say("row: music tick=" + std::to_string(tick) + " load=" + std::to_string(bgm->load_no) + " play=" + std::to_string(bgm->play_no) +
        " pause=" + (pause ? "1" : "0") + " movie=" + (movie ? "1" : "0") + " vol=" + std::to_string(bgm->vol) + " heard=" + heard +
        " played=" + std::to_string(coop::PlayedMusicVolume()) + " bank=" + std::to_string(sndGetSeDefVol(bgm->snd_id, 0)));
    for (coop::PlayerNo player : coop::AllPlayers()) { // the menu sounds of each player's passes this copy played and left out
        const coop::PassSoundsSeen sounds = coop::PassSoundsOf(player);
        if (sounds.played + sounds.left > 0) {
            Say("row: pass sound " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " played=" +
                std::to_string(sounds.played) + " left=" + std::to_string(sounds.left) + " se=" + std::to_string(sounds.last_se));
        }
    }
}

// The menu work rows' lines (DC2_ROW_MENU_WORK) for this copy's own menu of `owner`, open this tick (`opened`: its first).
void MenuWorkLines(coop::PlayerNo owner, bool opened, long long tick) {
    const coop::OwnMenuWorkSeen work = coop::OwnMenuWorkNow();
    Say("row: menu work " + std::to_string(owner.number()) + " tick=" + std::to_string(tick) + " own=" + std::to_string(work.own ? 1 : 0) +
        " apart=" + std::to_string(work.apart ? 1 : 0) + " world=" + std::to_string(work.world_writes) + " manual=" + std::to_string(work.manual_topics));
    int kept = 0, of = 0;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const std::optional<coop::MenuStorage> storage = coop::BodyMenuStorage(player);
        const int used = storage && storage->buffer != nullptr ? storage->buffer->stGetUsed() : -1;
        int &at_open = g_row.bodies_at_open[player.row()];
        if (opened) {
            at_open = used;
        }
        if (at_open >= 0) {
            ++of;
            kept += used == at_open ? 1 : 0;
        }
    }
    Say("row: menu bodies " + std::to_string(owner.number()) + " tick=" + std::to_string(tick) + " kept=" + std::to_string(kept) +
        " of=" + std::to_string(of));
}

// What the d-pad's Down did for each player this copy draws, said when it changes (test_link_menus.py): "row: panel <n> tick=<t> open=<0|1>
// menu=<0|1> cursor=<c>": its quick-loadout panel, whether its own menu is open here, and the top menu's cursor in it (-1: no menu).
// LOCAL, lifetime: process. The line last said: the test's own.
std::string g_panel_said;

void PanelLines(long long tick) {
    const std::optional<coop::PlayerNo> player = coop::ViewPlayer();
    const unsigned char *open = player ? coop::swap::ValueNamed(*player, "quick_loadout panel_open") : nullptr;
    if (open == nullptr) {
        return;
    }
    const bool menu = coop::OwnRow(*player).menu.open;
    const bool drawn = menu && coop::MenuOwner() == player && CMenuInterPt != nullptr;
    std::string line = std::string(" open=") + (*open != 0 ? "1" : "0") + " menu=" + (menu ? "1" : "0") + " cursor=" +
                       std::to_string(drawn ? CMenuInterPt->select_no : -1);
    if (std::exchange(g_panel_said, line) != line) {
        Say("row: panel " + std::to_string(player->number()) + " tick=" + std::to_string(tick) + line);
    }
}

// The window mode row (test_window.py): DC2_ROW_WINDOW=<copy>[,<copy>] (the copies that run as the second one of their folder, 0 none)
// puts a window in numbers in a headless copy's window's place (Kazarov's display.hpp DisplayUseWindow, made for tests): it takes
// each mode asked of it by the port's rule (window.hpp WindowConfig: both sizes 0 is fullscreen whatever fullscreen says). Said
// when it changes: "row: window tick=<t> shown=<fullscreen|WxH> set=<Windowed|Fullscreen> <WxH> file=<fullscreen> <width>x<height>"
// (the window; the settings in force; config.json's own three).
// LOCAL, lifetime: process. The row's window and what was last said: the test's own.
struct WindowRow {
    bool        read = false, on = false;
    WindowMode  shown;
    std::string said;
};
WindowRow g_window_row;

WindowMode ModeOf(const WindowConfig &config) {
    return {config.fullscreen || (config.width <= 0 && config.height <= 0), config.width, config.height};
}

void WindowLines(long long tick) {
    WindowRow &row = g_window_row;
    if (!row.read) {
        row.read = true;
        const char *later = std::getenv("DC2_ROW_WINDOW");
        if (row.on = later != nullptr; row.on) {
            row.shown = ModeOf(DisplayWindowConfig(SettingsGet()));
            DisplayUseWindow({.set_mode = [](const WindowConfig &config) {
                                  WindowModeResult result{.before = g_window_row.shown, .requested = ModeOf(config), .observed = ModeOf(config), .fullscreen_request = {}};
                                  g_window_row.shown = result.observed;
                                  return result;
                              },
                              .current_mode = [](WindowMode &mode) { mode = g_window_row.shown; return true; },
                              .take_event = [] { return false; }});
            if (std::strchr(later, '0' + ThisCopy()) != nullptr) {
                coop::WindowOpensAs(2);
            }
        }
    }
    if (!row.on) {
        return;
    }
    const auto size = [](int w, int h) { return std::to_string(w) + "x" + std::to_string(h); };
    const Config &now = ConfigGet();
    std::string line = std::string(" shown=") + (row.shown.fullscreen ? "fullscreen" : size(row.shown.width, row.shown.height)) + " set=" +
                       (now.fullscreen ? "Fullscreen " : "Windowed ") + size(now.window_width, now.window_height);
    if (line == row.said) {
        return;
    }
    row.said = line;
    char        bytes[1 << 14];
    std::size_t got = 0;
    if (std::FILE *file = std::fopen((PathsSaveRoot() / ".." / "config.json").lexically_normal().string().c_str(), "rb"); file != nullptr) {
        got = std::fread(bytes, 1, sizeof bytes, file);
        std::fclose(file);
    }
    const std::string_view text(bytes, got);
    const auto value = [&](const char *key) {
        const std::size_t at = text.find(key), colon = at == std::string_view::npos ? at : text.find(": ", at);
        return colon == std::string_view::npos ? std::string("none") : std::string(text.substr(colon + 2, text.find_first_of(",\r\n", colon) - colon - 2));
    };
    Say("row: window tick=" + std::to_string(tick) + line + " file=" + value("\"fullscreen\"") + " " + value("\"width\"") + "x" + value("\"height\""));
}

void SettingChange(long long tick) {
    const char *ask = std::getenv("DC2_ROW_SETTING");
    long long   at = 0;
    char        name[64];
    int         value = 0;
    if (g_settings_said.changed || ask == nullptr || std::sscanf(ask, "%lld:%63[a-z_.]:%d", &at, name, &value) != 3 || tick < at) {
        return;
    }
    const std::optional<coop::PlayerNo> leader = coop::SessionLeader();
    if (!leader || !coop::testhooks::PlaysHere(*leader)) {
        return;
    }
    for (int i = 0; i < coop::kSessionSettings; ++i) {
        if (const auto setting = static_cast<coop::SessionSetting>(i); std::strcmp(coop::SessionSettingName(setting), name) == 0) {
            g_settings_said.changed = true;
            coop::ChangeSessionSetting(*leader, setting, value);
            Say("row: setting tick=" + std::to_string(tick) + " " + name + "=" + std::to_string(value));
        }
    }
}

void SettingsLines(long long tick) {
    WindowLines(tick);
    SettingChange(tick);
    if (!g_settings_said.own_read) {
        g_settings_said.own_read = true;
        int which = 0;
        const char *own = std::getenv("DC2_ROW_COOP_OWN");
        for (OwnWrite &write : g_settings_said.own) {
            if (own != nullptr) {
                if (std::sscanf(own, "%d:%lld:%3[01]", &which, &write.tick, write.flags) == 3 && which == ThisCopy() && std::strlen(write.flags) == 3) {
                    write.done = false;
                }
                const char *comma = std::strchr(own, ',');
                own = comma != nullptr ? comma + 1 : nullptr;
            }
        }
    }
    for (OwnWrite &write : g_settings_said.own) {
        if (!write.done && tick >= write.tick) {
            write.done = true;
            const char *own = write.flags;
            coop::SetOwnCoopSettings(coop::CoopSettings{own[0] == '1', own[1] == '1', own[2] == '1'});
            Say("row: coop own file tick=" + std::to_string(tick) + " flags=" + own);
        }
    }
    const coop::SettingsShown &shown = coop::SettingsPageShown();
    char                       text[200];
    std::string                line;
    std::snprintf(text, sizeof text, " frames=%ld coop=%d lit=%d tabs=%d size=%d", shown.frames, shown.coop ? 1 : 0, shown.lit,
                  shown.tabs, shown.tab_size);
    line += text;
    for (int i = 0; i < shown.tabs && i < coop::kSettingsTabs; ++i) {
        const coop::SettingsBox &b = shown.tab[i];
        std::snprintf(text, sizeof text, " tab%d=%s@%.0f,%.0f,%.0f,%.0f", i, shown.tab_words[i], b.x, b.y, b.w, b.h);
        line += text;
    }
    std::snprintf(text, sizeof text, " row=%d rows=%d dims=%d", shown.row, shown.rows, shown.dims);
    line += text;
    for (int i = 0; i < shown.dims && i < coop::kSettingsRowsMost; ++i) {
        const coop::SettingsBox &b = shown.dim[i];
        std::snprintf(text, sizeof text, " dim%d=%.0f,%.0f,%.0f,%.0f", i, b.x, b.y, b.w, b.h);
        line += text;
    }
    std::snprintf(text, sizeof text, " number=%s values=%s refused=%ld game_row=%d game_first=%d help=", shown.number, shown.values,
                  shown.refused, shown.game_row, shown.game_first);
    line += text;
    line += shown.help;
    // (frames moves every frame: the line is said when anything but the count changed, with the count it had then)
    const std::string key = line.substr(line.find(" coop="));
    if (shown.frames > 0 && g_settings_said.page != key) {
        g_settings_said.page = key;
        Say("row: settings tick=" + std::to_string(tick) + line);
    }
    const std::string values = " force=" + Values(coop::CoopSettingsInForce()) + " own=" + Values(coop::OwnCoopSettings());
    if (g_settings_said.values != values) {
        g_settings_said.values = values;
        Say("row: coop settings tick=" + std::to_string(tick) + values);
    }
}

// The presses each world step took (the menu pace rows, test_menu_pace.py): a frame whose world stepped took the tick input the
// frame before left, so each new button in it says "row: took <n> tick=<t> w=<steps> down=<hex>".
void TookLines(long long tick) {
    const unsigned long steps = coop::WorldSteps();
    for (coop::PlayerNo player : coop::AllPlayers()) {
        coop::PlayerInput &took = g_row.took[player.row()];
        const int          down = took.read ? took.buttons & ~took.previous : 0;
        if (steps != g_row.took_steps && down != 0) {
            char line[96];
            std::snprintf(line, sizeof line, "row: took %d tick=%lld w=%lu down=%04x", player.number(), tick, steps, down);
            Say(line);
        }
        took = coop::TickRow(player).pad;
    }
    g_row.took_steps = steps;
}
