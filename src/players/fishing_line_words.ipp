// fishing_line_words.ipp: the rod, the line, the float and the hook of one fishing: the last line of the game's fishingobj.cpp (recipe 2702), whose statics they are. Jep, 2026-12-26.
#include "coop/players/fishing_word_list.hpp"

void coop::words::AddFishingLineWords(const WordSink &fields) {
    AddPlain(fields, WaterLevel);
    AddPlain(fields, LineTop);
    AddPlain(fields, LineTopDist);
    AddPlain(fields, CastingLureFlag);
    AddPlain(fields, CastingLureTime);
    AddPlain(fields, AddLineSpeed);
    AddPlain(fields, BattleFlag);
    AddPlain(fields, BattleLineDist);
    AddPlain(fields, ShowHari);
    AddPlain(fields, LureLessFlag);
    AddPlain(fields, NowMode);
    AddPlain(fields, NowFishSpeed);
    AddPlain(fields, NowFishRot);
    AddPlain(fields, ActionChanceNextCnt);
    AddPlain(fields, ActionChanceCnt);
    AddPlain(fields, ActionChanceDir);
    AddPlain(fields, RodPoint);
    AddPlain(fields, RodPointDist);
    AddPlain(fields, SaoFrame);
    AddPlain(fields, SaoDist);
    AddPlain(fields, LinePoint);
    AddPlain(fields, LurePoint);
    AddPlain(fields, FlyingPoint);
    AddPlain(fields, FishPoint);
    AddPlain(fields, CastingPoint);
    AddPlain(fields, ReleasePoint);
    AddPlain(fields, BattleStartPos);
    AddPlain(fields, LureObj);
    AddPlain(fields, UkiObj);
    AddPlain(fields, HariObj);
    AddPlain(fields, ChanceBarPos);
}
