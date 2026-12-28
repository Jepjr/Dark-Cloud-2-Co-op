// players_bodies_drawn.ipp: whose bodies the picture has (part of players_row.cpp, included in place: no unit of its own;
// debug\test\tests\test_chest_opener.py; DCO2-NEW-coop-chest-opener-seen). Jep, 2026-12-28.
// DC2_ROW_BODIES_DRAWN=1: each tick, of the picture drawn last: "row: bodies tick=<t> view=<the player this copy draws> drawn=<player 1's>/<player 2's>...":
// how many meshes of each player's own body, its shadow not among them, the picture's list has (0: that player is not to be seen; - no body). They are
// counted in every target: a body with an outline is drawn into the outline's picture first, and that is laid on the screen. A mesh is known by the frame it was
// drawn for, as the port's own pause picture knows its player's (menu_world.cpp CollectPlayerKeys).
void BodyKeys(const mgCFrame *frame, std::unordered_set<gfx::InterpKey> &keys) {
    for (; frame != nullptr; frame = frame->brother) {
        keys.insert(reinterpret_cast<gfx::InterpKey>(frame));
        if (frame->visual != nullptr) {
            keys.insert(reinterpret_cast<gfx::InterpKey>(frame->visual));
        }
        for (int i = 0; frame->frame_list != nullptr && i < frame->frame_num; ++i) { // (every frame of a model, on its root)
            if (const mgCFrame *const one = frame->frame_list[i]; one != nullptr) {
                keys.insert(reinterpret_cast<gfx::InterpKey>(one));
                if (one->visual != nullptr) {
                    keys.insert(reinterpret_cast<gfx::InterpKey>(one->visual));
                }
            }
        }
        BodyKeys(frame->child, keys);
    }
}

void BodiesDrawnFrame(long long tick) {
    static const bool asked = std::getenv("DC2_ROW_BODIES_DRAWN") != nullptr;
    const gfx::DisplayListRef list = asked ? mgPortLastListRef() : nullptr;
    if (!list) {
        return;
    }
    const auto  view = coop::ViewPlayer();
    std::string line = "row: bodies tick=" + std::to_string(tick) + " view=" + std::to_string(view ? view->number() : 0) + " drawn=";
    for (coop::PlayerNo player : coop::AllPlayers()) {
        line += player.row() > 0 ? "/" : "";
        const CActionChara *const body = coop::BodyOf(player);
        if (body == nullptr) {
            line += "-";
            continue;
        }
        std::unordered_set<gfx::InterpKey> keys;
        BodyKeys(body->CObjectFrame::frame, keys);
        for (int i = 0; body->lod != nullptr && i < body->lod_num; ++i) {
            BodyKeys(body->lod[i].frame, keys);
        }
        int meshes = 0;
        for (const gfx::detail::Entry &entry : list->entries) {
            if (const auto *mesh = std::get_if<gfx::detail::MeshEntry>(&entry)) {
                meshes += keys.contains(list->records[mesh->record].key) ? 1 : 0;
            }
        }
        line += std::to_string(meshes);
    }
    Say(line);
}
