// stand_in.cpp: see stand_in.hpp. Jep, 2026-12-27 (fish_body.cpp's own, moved here).
#include "coop/players/stand_in.hpp"

#include <cstring>
#include <utility>

#include "coop/core/log_line.hpp"

namespace coop {

void WriteFrame(mgCFrame *frame, const sceVu0FMATRIX local, KeptFrame &kept) {
    if (!kept.on) {
        kept.on = true;
        kept.use_srt = frame->use_srt;
        std::memcpy(kept.was, frame->trans_matrix, sizeof kept.was);
    }
    std::memcpy(kept.wrote, local, sizeof kept.wrote);
    frame->use_srt = 0; // (the pose is whole: its scale is one)
    frame->SetTransMatrix(kept.wrote);
}

void PutFrameBack(mgCFrame *frame, KeptFrame &kept) {
    if (!kept.on) {
        return;
    }
    kept.on = false;
    frame->use_srt = kept.use_srt;
    if (std::memcmp(frame->trans_matrix, kept.wrote, sizeof kept.wrote) == 0) { // (else its clip has posed it since)
        frame->SetTransMatrix(kept.was);
    }
    frame->changed = 1;
}

void SamePlace(CCharacter2 &from, CCharacter2 &to) {
    std::memcpy(to.position, from.position, sizeof to.position);
    std::memcpy(to.rotation, from.rotation, sizeof to.rotation);
    std::memcpy(to.scale, from.scale, sizeof to.scale);
    std::memcpy(to.velocity, from.velocity, sizeof to.velocity);
    to.move_accel = from.move_accel;
    to.sound_info = from.sound_info;
}

void ExchangeSlot(CSceneCharacter &slot, CSceneCharacter &seat) {
    alignas(CSceneCharacter) unsigned char aside[sizeof(CSceneCharacter)]; // (moved as plain bytes, as bodies.cpp LoadBody moves them)
    std::memcpy(aside, static_cast<void *>(&slot), sizeof slot);
    std::memcpy(static_cast<void *>(&slot), static_cast<void *>(&seat), sizeof slot);
    std::memcpy(static_cast<void *>(&seat), aside, sizeof slot);
    std::swap(slot.status, seat.status);
    std::swap(slot.type, seat.type);
    std::swap(slot.name, seat.name);
    std::swap(slot.tex_block, seat.tex_block);
    std::swap(slot.tex_block_num, seat.tex_block_num);
    std::swap(slot.texb, seat.texb);
    std::swap(slot.chara_no, seat.chara_no);
}

bool LoadStandIn(StandIn &in, const std::string &file, mgCMemory &memory) {
    constexpr int kQuadwords = 600000;
    in.file = file;
    in.seat.Initialize();
    in.body = nullptr;
    if (memory.stGetTop() == nullptr) {
        memory.stSetBuffer(reinterpret_cast<u_long128 *>(ArenaBlock(&memory, kQuadwords * sizeof(u_long128))), kQuadwords);
    }
    memory.stReset();
    in.pictures.SetTableBuffer(128, 2, &memory);
    in.pictures.Initialize(0, -1);
    in.body = dc2::memory::NewObject<CActionChara>(memory);
    if (in.body == nullptr) {
        return false;
    }
    in.body->Initialize(&memory);
    const model_assets::CharacterLoadOptions options{.model_memory = &memory, .motion_memory = &memory, .image_memory = &memory,
                                                     .textures = &in.pictures, .parent = nullptr, .texture_block = 0, .outline = false};
    std::string error;
    if (!model_assets::LoadCharacter(*in.body, file, "info", options, error) || in.body->CObjectFrame::frame == nullptr) {
        LogLine("players: a stand-in: %s does not load: %s", file.c_str(), error.c_str());
        return false;
    }
    return true;
}

bool SeatStandIn(StandIn &in, mgCMemory &memory) {
    return in.seat.AssignData(dc2::scene::CharacterResource::FromArena(memory, *in.body), "") != 0;
}

std::string HeroModelFile(HeroId hero, bool town) {
    const auto model = MainCharaModelName(hero.chr_no(), town ? 1 : 0);
    return model && !model->empty() ? dc2::character::ModelAssetPath(town ? "chara" : "mainchr", *model, false) : std::string{};
}

} // namespace coop
