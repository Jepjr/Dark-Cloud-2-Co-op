// pictures_put.ipp: the giver's pictures this copy lacks, made or moved into their slots as its state goes in (part of own_textures.cpp, included
// in place; see own_textures.hpp PicturesAhead, PicturesCheck and PicturesPut). Jep, 2026-12-29.

namespace {

// The slot a word of the giver's names in this copy's pool, or null.
mgCTexture *SlotAt(std::uint64_t at) {
    const mgCTextureManager &pool = mgTexManager;
    const auto               first = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(pool.texture_buf));
    if (pool.texture_buf == nullptr || pool.texture_max <= 0 || at < first || (at - first) % sizeof(mgCTexture) != 0 ||
        (at - first) / sizeof(mgCTexture) >= static_cast<std::uint64_t>(pool.texture_max)) {
        return nullptr;
    }
    return pool.texture_buf + (at - first) / sizeof(mgCTexture);
}

std::vector<coop::state::PoolPicture> PicturesHere() {
    std::vector<coop::state::PoolPicture> out;
    for (int i = 0; mgTexManager.texture_buf != nullptr && i < mgTexManager.texture_max; ++i) {
        const mgCTexture &texture = mgTexManager.texture_buf[i];
        if (Live(texture)) { // (an own menu's too: it may hold a slot; its pixels are no giver's)
            out.push_back({reinterpret_cast<std::uintptr_t>(&texture), coop::state::TextureKey(texture),
                           !Own(&texture) && !coop::state::StandIn(texture) && coop::state::PictureCanMove(&texture)});
        }
    }
    return out;
}

// What a picture the giver names by its file is entered from here.
coop::state::PictureSource SourceOf(const coop::state::GiverTexture &one, std::function<void()> &decode) {
    const auto parts = coop::state::KeyPartsOf(one.key);
    return one.from && parts && parts->bpp == 32 ? coop::state::PictureSourceOf(*one.from, parts->name, parts->width, parts->height, decode) : coop::state::PictureSource{};
}

} // namespace

struct coop::state::PicturesAhead {
    std::vector<GiverTexture>           lacking;
    std::size_t                         found = 0; // of them, looked for in this copy's data
    std::vector<std::pair<std::string, PictureSource>> sources; // by key: the put asks for them again
    std::vector<std::function<void()>>  decodes;   // (the thread's; each holds what it reads)
    std::atomic<bool>                   done{false}, stop{false};
    std::thread                         thread;
    ~PicturesAhead() {
        stop.store(true);
        if (thread.joinable()) {
            thread.join();
        }
    }
};

namespace {

// What was found ahead for this very picture; else it is looked for now.
coop::state::PictureSource SourceNow(const coop::state::GiverTexture &one, const coop::state::PicturesAhead *ahead) {
    if (ahead != nullptr) {
        for (const auto &[key, source] : ahead->sources) {
            if (key == one.key && one.from && source.source == one.from->source) {
                return source;
            }
        }
    }
    std::function<void()> decode;
    return SourceOf(one, decode);
}

} // namespace

std::shared_ptr<coop::state::PicturesAhead> coop::state::PicturesAheadOf(const std::vector<GiverTexture> &giver) {
    auto out = std::make_shared<PicturesAhead>();
    for (const GiverTexture &one : giver) {
        const mgCTexture *const slot = SlotAt(one.at);
        if (one.from && slot != nullptr && (!Live(*slot) || TextureKey(*slot) != one.key)) {
            out->lacking.push_back(one);
        }
    }
    out->done.store(out->lacking.empty());
    return out;
}

std::vector<std::string> coop::state::PictureModels(const PicturesAhead &ahead) {
    std::vector<std::string> out;
    for (const GiverTexture &one : ahead.lacking) {
        if (!one.from->source.ends_with(".json") && std::find(out.begin(), out.end(), one.from->source) == out.end()) {
            out.push_back(one.from->source);
        }
    }
    return out;
}

bool coop::state::PicturesReady(PicturesAhead &ahead) {
    const auto began = std::chrono::steady_clock::now();
    while (ahead.found < ahead.lacking.size()) { // (a document not read yet is read here: a few a frame)
        std::function<void()> decode;
        const GiverTexture   &one = ahead.lacking[ahead.found++];
        ahead.sources.emplace_back(one.key, SourceOf(one, decode));
        if (ahead.sources.back().second.entry != nullptr && decode) {
            ahead.decodes.push_back(std::move(decode));
        }
        if (std::chrono::steady_clock::now() - began > std::chrono::milliseconds(2)) {
            return false;
        }
    }
    if (!ahead.done.load() && !ahead.thread.joinable()) {
        ahead.thread = std::thread([&ahead] {
            const auto start = std::chrono::steady_clock::now();
            for (std::size_t i = 0; i < ahead.decodes.size() && !ahead.stop.load(); ++i) {
                try {
                    ahead.decodes[i]();
                } catch (const std::exception &) { // (the check says it by name)
                }
            }
            coop::LogLine("state: %zu of the %zu pictures the giver has and this copy lacks decoded ahead in %.1f ms\n", ahead.decodes.size(), ahead.lacking.size(),
                          std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
            ahead.done.store(true);
        });
    }
    return ahead.done.load();
}

std::vector<coop::state::PictureDue> coop::state::PicturesCheck(const std::vector<GiverTexture> &giver, const PicturesAhead *ahead) {
    const mgCTextureManager &pool = mgTexManager;
    std::vector<PoolPicture> theirs;
    std::vector<PictureSource> sources;
    const std::vector<PoolPicture> here = PicturesHere();
    std::vector<std::pair<std::uint64_t, std::string>> have;
    for (const PoolPicture &one : here) {
        have.emplace_back(one.at, one.key);
    }
    for (const GiverTexture &one : giver) {
        const bool lies = std::binary_search(have.begin(), have.end(), std::pair(one.at, one.key));
        sources.push_back(lies ? PictureSource{} : SourceNow(one, ahead));
        theirs.push_back({one.at, one.key, PictureDecodes(sources.back())});
    }
    const PictureMoves      moves = MovesFor(here, theirs);
    std::vector<PictureDue> out;
    for (const PictureMoves::Enter &enter : moves.enters) {
        const GiverTexture &one = giver[enter.giver];
        const auto          parts = KeyPartsOf(one.key);
        if (one.stand_in || SlotAt(one.at) == nullptr || !parts || mgTexManager.GetTextureBlock(parts->block) == nullptr) {
            continue; // (refused by name, as any that is not told here)
        }
        out.push_back({one.at, parts->name, parts->block, enter.from.value_or(0), enter.from ? PictureSource{} : sources[enter.giver]});
    }
    // (a name link for each while the old ones are in use yet; all or none: one left out may lie in another's way)
    if (out.size() != moves.enters.size() || pool.hash_stack == nullptr || static_cast<int>(out.size()) > pool.hash_max - pool.hash_num) {
        return {};
    }
    if (!out.empty()) {
        out.front().leaves = moves.leaves;
    }
    return out;
}

void coop::state::PicturesPut(const std::vector<PictureDue> &due) {
    if (due.empty()) {
        return;
    }
    const auto         began = std::chrono::steady_clock::now();
    mgCTextureManager &pool = mgTexManager;
    std::map<std::uint64_t, std::shared_ptr<void>> taken;
    for (const PictureDue &one : due) {
        if (one.moved_from != 0) {
            taken[one.moved_from] = PictureTaken(SlotAt(one.moved_from));
        }
    }
    for (const std::uint64_t at : due.front().leaves) {
        pool.DeleteTexture(SlotAt(at));
    }
    for (const PictureDue &one : due) {
        mgCTexture *const slot = SlotAt(one.at);
        // The slot is handed out next. The free list needs no more care than that: the giver's comes with the state in this same frame.
        pool.texture_num = std::min(pool.texture_num, pool.texture_max - 1);
        pool.texture_stack[pool.texture_num] = slot;
        const mgCTexture *const entered = one.moved_from != 0 ? PictureEnterTaken(pool, one.block, taken[one.moved_from], one.name)
                                                              : PictureEnter(pool, one.block, one.source, one.name);
        if (entered != slot) {
            coop::LogLine("state: CHECK picture %s of block %d did not enter the giver's slot %d\n", one.name.c_str(), one.block, static_cast<int>(slot - pool.texture_buf));
        }
    }
    const auto moved = std::count_if(due.begin(), due.end(), [](const PictureDue &one) { return one.moved_from != 0; });
    coop::LogLine("state: %zu pictures of the giver's put in its slots here, %d of them moved from another, the first %s of block %d; %zu given up; %.1f ms\n", due.size(),
                  static_cast<int>(moved), due.front().name.c_str(), due.front().block, due.front().leaves.size(),
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
}
