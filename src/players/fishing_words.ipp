// fishing_words.ipp: one fishing's words but its arenas, which are each player's own by address (fishers-own.md): the last line of the game's fishing.cpp (recipe 2701), whose statics they are. Jep, 2026-12-26.
#include "coop/players/fishing_word_list.hpp"

void coop::words::AddFishingWords(const WordSink &fields) {
    AddPlain(fields, EffectMan);
    AddPlain(fields, UkiRod);
    AddPlain(fields, LureRod);
    AddPlain(fields, Uki);
    AddPlain(fields, Lure);
    AddPlain(fields, Hari);
    AddPlain(fields, FishingTexb);
    AddPlain(fields, FishTexb);
    AddPlain(fields, SystemTexb);
    AddPlain(fields, EsaTexb);
    AddPlain(fields, MainChara);
    AddPlain(fields, FishChara);
    AddPlain(fields, EsaChara);
    AddPlain(fields, CursorChara);
    AddPlain(fields, RodHand);
    AddPlain(fields, UkiFrame);
    AddPlain(fields, LureFrame);
    AddPlain(fields, HariFrame);
    AddPlain(fields, oldPadRx);
    AddPlain(fields, oldPadRy);
    AddPlain(fields, CastOKFlag);
    AddPlain(fields, RunEventNo);
    AddPlain(fields, MardanEventMap);
    AddPlain(fields, MardanEventPlace);
    AddPlain(fields, CharaMode, "CharaMode");
    AddPlain(fields, NextCharaMode, "NextCharaMode");
    AddPlain(fields, fgLoopMode, "fgLoopMode");
    AddPlain(fields, fgLoopStep, "fgLoopStep");
    AddPlain(fields, fgLoopCnt, "fgLoopCnt");
    AddPlain(fields, RodNo, "RodNo");
    AddPlain(fields, EsaNo, "EsaNo");
    AddPlain(fields, LocalEsaNo);
    AddPlain(fields, FavoredEsa);
    AddPlain(fields, LureNo, "LureNo");
    AddPlain(fields, CastDist, "CastDist");
    AddPlain(fields, CastDistSizeRate, "CastDistSizeRate");
    AddPlain(fields, UkiMode, "UkiMode");
    AddPlain(fields, UkiModeCnt, "UkiModeCnt");
    AddPlain(fields, RodActionPoint, "RodActionPoint");
    AddPlain(fields, dc2::fishing::read_storage);
    AddPlain(fields, LoadFishFlag);
    AddPlain(fields, LoadExMotionFlag);
    AddPlain(fields, LineTension, "LineTension");
    AddPlain(fields, addLineTension, "addLineTension");
    AddPlain(fields, MinLineTension);
    AddPlain(fields, LineMaxLen);
    AddPlain(fields, LineMinLen);
    AddPlain(fields, FishMaxLen);
    AddPlain(fields, FishMinLen);
    AddPlain(fields, BattleCount, "BattleCount");
    AddPlain(fields, WindReel, "WindReel");
    AddPlain(fields, RodStatus, "RodStatus");
    AddPlain(fields, RodStatusCnt, "RodStatusCnt");
    AddPlain(fields, ActionCount, "ActionCount");
    AddPlain(fields, ActionDecCount, "ActionDecCount");
    AddPlain(fields, RetCode, "RetCode");
    AddPlain(fields, DrawHit);
    AddPlain(fields, DrawCongra);
    AddPlain(fields, BattleBgmCnt);
    AddPlain(fields, ex_mtn_storage);
    AddPlain(fields, TheadID);
    AddPlain(fields, ThreadRunning);
    AddPlain(fields, CastStep, "CastStep");
    AddPlain(fields, CastCount, "CastCount");
    AddPlain(fields, CastTime, "CastTime");
    AddPlain(fields, CastMotionCnt);
    AddPlain(fields, RodActFlag);
    AddPlain(fields, UkiCameraFlag);
    AddPlain(fields, UkiCamOldRot);
    AddPlain(fields, FalseStep);
    AddPlain(fields, FalseStep2);
    AddPlain(fields, FalseMotionCount);
    AddPlain(fields, GetItemRet, "GetItemRet");
    AddPlain(fields, FishMesNo);
    AddPlain(fields, FishFontH);
    AddPlain(fields, FishPlaceMapNum);
    AddPlain(fields, FishPlaceMap);
    AddPlain(fields, fpStack);
    AddPlain(fields, fpNowFishPlaceMap);
    AddPlain(fields, fpNowFishPlaceMapNum);
    AddPlain(fields, CastPoint);
    AddPlain(fields, CastPointCur);
    AddPlain(fields, RodData);
    AddPlain(fields, FishData);
    AddPlain(fields, CameraInfo);
    AddPlain(fields, UkiCameraInfo);
}

// The loader asked for its file, or is about to, and has not taken it from the game's one queue of reads yet. The rod is the first thing it makes of it.
bool coop::words::FishingFileAwaited() {
    return fgLoopMode == 0 && ThreadRunning != 0 && step_end_flag == 0 && UkiRod == nullptr;
}
void coop::words::FishingStartsAnew() {
    UkiRod = nullptr;
}

coop::words::FishingArenas coop::words::FishingArenasOfGame() {
    return {&EsaStack, &SndStack, &MotionBuff, &ReadStack, &FishStack};
}
