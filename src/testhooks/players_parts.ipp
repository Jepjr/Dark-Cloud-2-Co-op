// players_parts.ipp: walks to the outer parts of Palm Brinks and what is there (part of players_row.cpp, included in place: no unit of its own;
// s10-part-each). Steps are the world's since the row's start, one count on every copy.
// DC2_ROW_PART_WALK="<step>:<player>:<x>,<y>,<z>:<pace>;..."  pace 0: the player stands there, on the ground nearest to y. Over 0: from that
//   step on it is taken towards x, z by so much a step, on every copy; the game's own step finds its height and its ground, and the town's
//   own walk reads the part. Under 0: the player stands before the character of the scene slot x, the way that one looks.
// DC2_ROW_PART_SHOTS="<step>;..."  this copy's picture at that step, part-<step>.png beside its row log.
// Every 10th step: "row: parts step=<s> player=<n> at=<x>,<y>,<z> foot=<y|none> slot=<the map slot of that ground|-1>", for each player, and
// "row: parts step=<s> maps=<slot>:<name>:<drawn 0|1>,... now=<sub map> load=<step of the background load> memory=<used>/<size>".
struct PartWalks {
    struct Walk {
        long long step = 0;
        int       player = 0;
        float     to[3]{};
        float     pace = 0.0f;
        bool      done = false;
    };
    std::vector<Walk>      walks;
    std::vector<long long> shots;
    long long              from = -1, last = -1;
    bool                   read = false;
};
// LOCAL, lifetime: process. The test's walks, as read from its words.
PartWalks g_part_walks;

