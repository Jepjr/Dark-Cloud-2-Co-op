// hello_mods.ipp: the MoonFactory mods this copy runs, as its Hello says them (part of hello_fill.cpp, inside its unnamed namespace,
// after PackDigest). Jep, 2026-12-22; DCO2-NEW-coop-mf-mod-set. DC1's moonmod::Runtime::ModSet and netplay_hello.cpp PutMods: each
// running mod's id, name, version, the hash of its files and of its settings; a "local" one left out.
// What its manifest cannot say (MoonFactory refuses a mod.json with a field it does not know) a coop.json beside it does:
//   {"coop": "required" | "host_only" | "local", "settings": {"<setting's id>": "individual" | "host" | "menu"}}
// "coop" as Dark Cloud 1's manifest field; none, or a word we do not know: required. "settings" as DC1's netplay_moon_settings.cpp.
// Which settings must be alike: every one but those the file calls individual; no word, or one we do not know: compared. DC1 compares
// its menu-only ones alone, as its session carries the host's others to every copy: narrow this to them once ours does
// (debug\coord\specs\mf-mods-in-step.md).
// Load order: MoonFactory does not say its own, and lists its mods by id. It makes the order from the ids and what each manifest asks
// for, both compared here, so the same list is the same order; a list in another order is refused too.
#ifdef COOP_MOONFACTORY

struct ModFiles {
    std::uint64_t         digest = 0;
    std::string           role;       // coop.json's "coop"
    std::set<std::string> individual; // ... and the settings it calls individual
};

// LOCAL, lifetime: process. What was read of each running mod's folder (read again when MoonFactory loads its mods anew), and the
// digest of the mods the last Hello said.
struct RunningMods {
    std::string                     loaded; // the mods the folders were read for
    std::map<std::string, ModFiles> files;  // by id
    Sha256Digest                    said{};
};
RunningMods g_mods;

std::uint64_t Eight(const Sha256Digest &digest) {
    std::uint64_t value = 0;
    std::memcpy(&value, digest.data(), sizeof value);
    return value;
}

ModFiles ReadModFiles(const fs::path &root) {
    ModFiles files;
    files.digest = Eight(PackDigest(root));
    std::ifstream in(root / "coop.json", std::ios::binary);
    const auto    doc = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json();
    if (!doc.is_object()) {
        return files;
    }
    if (const auto role = doc.find("coop"); role != doc.end() && role->is_string()) {
        files.role = role->get<std::string>();
    }
    if (const auto settings = doc.find("settings"); settings != doc.end() && settings->is_object()) {
        for (const auto &[id, word] : settings->items()) {
            if (word.is_string() && word.get<std::string>() == "individual") {
                files.individual.insert(id);
            }
        }
    }
    return files;
}

// Whether the mod's native library runs here. Trust alone does not say it (a trusted one that fails to load leaves the mod Loaded, its Lua
// running), and MoonFactory keeps the outcome as this text alone (its runtime.cpp LoadEnabled; the build with MoonFactory stops when that file
// no longer sets it: MoonFactory.psm1 Assert-NativeText reads it from here). Any other text counts as not running, and is said in the log.
bool NativeRuns(const moonmod::ModRecord &record) {
    return !record.manifest.native_library.empty() && record.native_trusted && record.native_status == "Trusted native extension is running.";
}

coop::session::GameMods GameModsNow() {
    const moonmod::Runtime                &runtime = moonmod::SharedRuntime();
    std::vector<const moonmod::ModRecord *> running;
    std::string                             loaded;
    for (const moonmod::ModRecord &record : runtime.Mods()) {
        if (record.valid_manifest && record.state == moonmod::ModState::Loaded) {
            running.push_back(&record);
            loaded += record.id + (record.native_trusted ? "+\n" : "\n"); // (a native part's trust given or taken loads every mod anew)
        }
    }
    const bool anew = loaded != g_mods.loaded;
    if (anew) {
        g_mods.loaded = loaded;
        g_mods.files.clear();
    }
    std::vector<coop::session::HelloMod> mods;
    for (const moonmod::ModRecord *record : running) {
        const auto [at, fresh] = g_mods.files.try_emplace(record->id);
        if (fresh) {
            at->second = ReadModFiles(record->package_root);
        }
        const ModFiles &files = at->second;
        if (files.role == "local") {
            continue;
        }
        coop::session::HelloMod mod;
        mod.id = record->id;
        mod.name = record->manifest.name;
        mod.version = record->manifest.version;
        mod.files = files.digest;
        mod.role = files.role == "host_only" ? coop::session::ModRole::kHostOnly : coop::session::ModRole::kRequired;
        mod.native = NativeRuns(*record);
        Sha256 all;
        for (const moonmod::SettingDefinition &setting : record->manifest.settings) {
            if (files.individual.contains(setting.id)) {
                continue;
            }
            // (as it is stored, its type too: MoonFactory gives a mod 10 and 10.0 as an integer and a float, and a call that takes the one
            // refuses the other)
            const std::string line = setting.id + "=" + runtime.Setting(record->id, setting.id).dump(-1, ' ', true, nlohmann::json::error_handler_t::replace);
            all.Add(line.c_str(), line.size() + 1);
            Sha256 one;
            one.Add(line.data(), line.size());
            mod.setting_checks.push_back(one.Done()[0]);
            mod.setting_names.push_back(setting.name.empty() ? setting.id : setting.name);
        }
        mod.settings = Eight(all.Done());
        if (anew) {
            coop::LogLine("hello: mod %s %s, files %016llx, settings %016llx%s%s\n", mod.id.c_str(), mod.version.c_str(),
                          static_cast<unsigned long long>(mod.files), static_cast<unsigned long long>(mod.settings), mod.native ? ", native" : "",
                          mod.role == coop::session::ModRole::kHostOnly ? ", host only" : "");
        }
        if (anew && record->native_trusted && !mod.native) {
            coop::LogLine("hello: mod %s: its native part is trusted and does not run: %s\n", mod.id.c_str(), record->native_status.c_str());
        }
        mods.push_back(std::move(mod));
    }
    return coop::session::GameModsOf(std::move(mods));
}

#endif
