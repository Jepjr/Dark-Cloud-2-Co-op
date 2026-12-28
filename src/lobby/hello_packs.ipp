// hello_packs.ipp: what of this copy's datapacks everyone in one game must have alike, as its Hello says it (part of hello_fill.cpp, inside
// its unnamed namespace). Jep, 2026-12-27; DCO2-NEW-coop-s7-packs-by-content. DC1's coop_samedata.* (DCO-4233, DCO-4236, DCO-4238): a pack is
// compared by what the game reads of it, never by its archive's or its folder's bytes.
// Left out, as nothing in the step reads them:
//   pictures  every .png: a texture keeps the size its document says, whatever its picture's (ChronicleTwo docs\PC.md)
//   samples   the .wav files of a sound bank (<name>.sound\): the mixer's own, never read back (DCO2-NEW-coop-s7-av-frames)
//   notes     a file the disc's data does not have and no loader of the game takes (Note)
//   a file that says what the disc's own says
// Compared, though it is sound or picture: a voice line (sound\*.wav), whose level and end a script waits for, and a movie, whose length is
// the event's. A JSON or glTF document counts by its values (spaces, line ends and the order of names are none), any other file by its bytes.
// Which pack's file the game takes is known only as it reads it: one that is not valid falls to the next pack's (native_config.hpp Read).
// So for each name every file that could supply it counts, in the order the game tries them, down to the first that is the disc's own.

// A pack the game loads, or was to load: no mount, it could not (CoopSeamDataPack).
struct Pack {
    std::string                       name; // its folder's or archive's name, as datapacks.json has it (".zip" off)
    std::shared_ptr<const vfs::Mount> mount;
};
struct PackSet {
    Sha256Digest                          digest{}; // all zero: nothing that counts
    std::vector<coop::session::HelloPack> packs;    // those that count or could not be read, in load order
    int                                   files = 0, counted = 0; // files in the packs, and of them compared
    std::uint64_t                         bytes = 0;              // read for it
};

bool EndsWithAny(std::string_view text, std::initializer_list<std::string_view> ends) {
    return std::any_of(ends.begin(), ends.end(), [text](std::string_view end) { return text.ends_with(end); });
}

// Whether a file the disc's data does not have (its folded name) is one no loader of the game takes: a kind it has no reader for, a text
// or a document beside the pack's folders, or a readme anywhere.
bool Note(std::string_view key) {
    const std::size_t      slash = key.rfind('/');
    const std::string_view file = slash == std::string_view::npos ? key : key.substr(slash + 1);
    const bool             bare = file.find('.') == std::string_view::npos, text = bare || file.ends_with(".txt");
    if (EndsWithAny(file, {".md", ".htm", ".html", ".rtf", ".pdf", ".doc", ".docx", ".url", ".nfo", ".db", ".ds_store", ".jpg", ".jpeg", ".gif",
                           ".webp", ".psd"})) {
        return true;
    }
    if (slash == std::string_view::npos) {
        return text || file.ends_with(".json");
    }
    return text && (file.starts_with("readme") || file.starts_with("license") || file.starts_with("licence") || file.starts_with("changelog") ||
                    file.starts_with("credits"));
}

bool Document(std::string_view key) {
    return EndsWithAny(key, {".json", ".gltf"});
}

// What a file says, as one digest: a document's values, any other's bytes. Nothing: it cannot be read (the game goes on to the next then too),
// or `stop` was asked, at each piece (a movie may be hundreds of MB, and the game's end waits for this thread): the caller asks which.
std::optional<Sha256Digest> Says(const vfs::Ref &file, bool document, std::uint64_t *read, const std::stop_token &stop) {
    const std::optional<std::uint64_t> size = vfs::Size(file);
    if (!size) {
        return std::nullopt;
    }
    *read += *size;
    Sha256 sha;
    // (a movie is read by its pieces: the game takes no other file past 256 MB)
    std::optional<vfs::StoredRange> range = document ? std::nullopt : vfs::Stored(file);
    if (const auto host = document ? std::nullopt : vfs::HostPath(file); host && !range) {
        range = vfs::StoredRange{.file = *host, .offset = 0, .length = *size};
    }
    if (range) {
        std::ifstream     in(range->file, std::ios::binary);
        std::vector<char> chunk(1 << 20);
        in.seekg(static_cast<std::streamoff>(range->offset));
        for (std::uint64_t left = range->length; left > 0;) {
            const auto want = static_cast<std::streamsize>(std::min<std::uint64_t>(left, chunk.size()));
            if (stop.stop_requested() || !in.read(chunk.data(), want)) {
                return std::nullopt;
            }
            sha.Add(chunk.data(), static_cast<std::size_t>(want));
            left -= static_cast<std::uint64_t>(want);
        }
        return in ? std::optional(sha.Done()) : std::nullopt;
    }
    std::vector<std::uint8_t> bytes;
    if (!vfs::Read(file, bytes)) {
        return std::nullopt;
    }
    if (document) {
        if (const auto values = nlohmann::json::parse(bytes.begin(), bytes.end(), nullptr, false); !values.is_discarded()) {
            const std::string text = values.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
            sha.Add(text.data(), text.size());
            return sha.Done();
        }
    }
    sha.Add(bytes.data(), bytes.size());
    return sha.Done();
}

// by_bytes, the twin: every file counts, by its bytes, as before. Nothing: stopped.
std::optional<PackSet> ReadPackSet(const std::vector<Pack> &packs, const std::shared_ptr<const vfs::Mount> &disc, bool by_bytes, const std::stop_token &stop) {
    struct Supply {
        std::size_t pack;
        vfs::Ref    file;
    };
    PackSet                                    set;
    std::map<std::string, std::vector<Supply>> names; // each name the game may ask for: the packs' files for it, the first it tries first
    for (std::size_t p = packs.size(); p-- > 0;) {    // (a later pack goes before an earlier one)
        const std::size_t count = packs[p].mount ? packs[p].mount->Count() : 0;
        for (std::size_t i = 0; i < count; ++i) {
            const std::string physical = vfs::FoldKey(packs[p].mount->Name(i));
            std::string       key = physical;
            ++set.files;
            if (!by_bytes && physical.ends_with(".json")) { // (a gameplay document may leave its folder's name out: datapacks::GameplayCandidates)
                const std::string logical = physical.starts_with("gameplay/") ? physical.substr(9) : physical;
                if (vfs::Find(disc, "gameplay/" + logical) && !vfs::Find(disc, logical)) {
                    key = "gameplay/" + logical;
                }
            }
            if (!by_bytes && (key.ends_with(".png") || (key.ends_with(".wav") && key.find(".sound/") != std::string::npos) ||
                              (!vfs::Find(disc, key) && Note(key)))) {
                continue;
            }
            std::vector<Supply> &files = names[key];
            // (one pack with the document in both places: the game tries the one under gameplay\ first)
            const bool first = key == physical && !files.empty() && files.back().pack == p;
            files.insert(first ? files.end() - 1 : files.end(), Supply{p, vfs::Ref(packs[p].mount, i)});
        }
    }
    Sha256              all;
    std::vector<Sha256> each(packs.size());
    std::vector<bool>   counts(packs.size()), unread(packs.size());
    for (const auto &[key, files] : names) {
        const bool                  document = !by_bytes && Document(key);
        const vfs::Ref              own = by_bytes ? vfs::Ref() : vfs::Find(disc, key);
        std::optional<Sha256Digest> own_says;
        std::vector<Sha256Digest>   kept;
        for (const Supply &supply : files) {
            const std::optional<Sha256Digest> says = Says(supply.file, document, &set.bytes, stop);
            if (stop.stop_requested()) {
                return std::nullopt; // (never taken for a file that cannot be read)
            }
            if (!says) {
                unread[supply.pack] = true;
                coop::LogLine("hello: %s cannot be read\n", supply.file.Display().c_str());
                continue;
            }
            if (own && !own_says && (document || vfs::Size(own) == vfs::Size(supply.file))) {
                own_says = Says(own, document, &set.bytes, stop);
                if (stop.stop_requested()) {
                    return std::nullopt;
                }
            }
            if (own_says == says) {
                break; // (the disc's own, which is valid: the game looks no further)
            }
            if (!kept.empty() && kept.back() == *says) {
                continue;
            }
            kept.push_back(*says);
            counts[supply.pack] = true;
            each[supply.pack].Add(key.c_str(), key.size() + 1); // (with its terminating zero: one name never runs into the next)
            each[supply.pack].Add(says->data(), says->size());
        }
        if (!kept.empty()) {
            const std::uint64_t many = kept.size();
            all.Add(key.c_str(), key.size() + 1);
            all.Add(&many, sizeof many);
            for (const Sha256Digest &says : kept) {
                all.Add(says.data(), says.size());
            }
            set.counted += static_cast<int>(kept.size());
        }
    }
    if (set.counted != 0) {
        set.digest = all.Done();
    }
    for (std::size_t p = 0; p < packs.size(); ++p) {
        if (!counts[p] && !unread[p] && packs[p].mount) {
            continue; // (each player's own business: never named)
        }
        coop::session::HelloPack pack;
        pack.name = packs[p].name;
        pack.unread = unread[p] || !packs[p].mount;
        if (counts[p]) {
            const Sha256Digest digest = each[p].Done();
            std::memcpy(&pack.hash, digest.data(), sizeof pack.hash);
        }
        set.packs.push_back(std::move(pack));
    }
    return set;
}
