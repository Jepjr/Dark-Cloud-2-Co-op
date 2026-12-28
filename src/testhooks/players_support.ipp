// players_support.ipp: the support character rows (test_support.py; s10-support-own), part of players_row.cpp. Jep, 2026-12-20.
// DC2_ROW_SUPPORT="<tick>:<player>:<townsperson>" makes the townsperson the player's support character by the game's own calls (the
// debug menu's: JoinPartyChara if it never joined, SetPartyCharaStatus IN_PARTY), in the player's own pass, on every copy:
// "row: support pick player <n> npc=<p> tick=<t>". DC2_ROW_WEAR="<tick>:<player>:<points>" takes so many points of durability
// from every weapon in the player's bag ("row: support wear player <n> points=<p> tick=<t>"). DC2_ROW_NPC_HOURS="<tick>:1:<hours>"
// sets the townsfolk's refresh clock back so many hours ("row: support hours=<h> tick=<t>"). DC2_ROW_LEVEL="<tick>:<player>:0"
// levels up the melee weapon of the hero the player plays by the game's own LevelUp in its own pass: "row: support level player <n>
// item=<i> kind=<item type> fusion=<before>,<after> gain=<the weapon's own gain a level> attributes=<sum before>,<after> tick=<t>".
// DC2_ROW_GAUGE="<tick>:<player>:<points>" gives the player's support character that many ability points ("row: support gauge player <n> points=<p>
// tick=<t>"; s10-bruno).
// With any of them, as it changes: "row: support <n> tick=<t> pick=<the game's NowPartyCharaID for the player> wear=<the bag's
// weapons' durability, summed> gauge=<the pick's ability points, -1 none> map=<1: the floor's map shows its unexplored rooms, 0: not,
// -1: no floor here> life=<the player's hero's life, of the hero's most, in hundredths> folk=<how
// many townsfolk have joined, as the player's own values have it>".

