// link_fields.ipp: the field and part lines, and the link's lines (part of link_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
namespace {

// DC2_LINK_FIELDS=<n> (a diagnosis: which field two copies' worlds differ in from an anchor): every field the step sums, of the
// first n frames from the anchor (an arriver's own, the leader's newest), as each copy has it when it says the frame's total:
// "row: link field frame=<f> <part>/<field>=<sum>" (spaces in names as '_').
void FieldLines(long long frame, const coop::link::Now &now, void (*say)(const std::string &)) {
    if (g_link_row.fields < 0) {
        const char *fields = std::getenv("DC2_LINK_FIELDS");
        g_link_row.fields = fields != nullptr ? std::max(0, std::atoi(fields)) : 0;
    }
    const long long from = now.arriving ? now.arrived_from : now.anchor_from;
    if (g_link_row.fields == 0 || from < 0 || frame < from || frame >= from + g_link_row.fields) {
        return;
    }
    if (const CSaveData *save = GetSaveData(); save != nullptr) { // (and the save image's bytes: save-<f>.bin in the copy's folder)
        if (std::FILE *out = std::fopen(("save-" + std::to_string(frame) + ".bin").c_str(), "wb"); out != nullptr) {
            std::fwrite(save, sizeof *save, 1, out);
            std::fclose(out);
        }
    }
    for (const coop::SummedField &field : coop::SummedFields()) {
        std::string name = field.part + "/" + field.field;
        std::replace(name.begin(), name.end(), ' ', '_');
        char line[200];
        std::snprintf(line, sizeof line, "row: link field frame=%lld %s=%016llx", frame, name.c_str(), static_cast<unsigned long long>(field.sum));
        say(line);
    }
}

// DC2_ROW_PART: one world part's fields at a frame, as the sum reads them (VisitWorldPart), each said as 32-bit words.
class PartDump final : public coop::state::Fields {
public:
    PartDump(long long frame, const char *part, void (*say)(const std::string &)) : frame_(frame), part_(part), say_(say) {}
    void Field(const char *name, const void *data, std::size_t size) override {
        const auto *bytes = static_cast<const unsigned char *>(data);
        std::string words;
        char        word[16];
        for (std::size_t at = 0; at < size; at += 4) {
            std::uint32_t value = 0;
            std::memcpy(&value, bytes + at, std::min<std::size_t>(4, size - at));
            std::snprintf(word, sizeof word, "%s%08x", at ? "," : "", value);
            words += word;
        }
        if (std::strcmp(part_, "characters") == 0 && std::strcmp(name, "slot") == 0 && size == sizeof(int)) {
            int slot = 0;
            std::memcpy(&slot, data, sizeof slot);
            CScene      *scene = GetMainScene();
            CCharacter2 *chara = scene != nullptr ? scene->GetCharacter(slot) : nullptr;
            char         chara_name[sizeof chara->name + 1] = {};
            if (chara != nullptr) {
                std::memcpy(chara_name, chara->name, sizeof chara->name);
            }
            Say(std::to_string(n_) + "/name=" + (chara_name[0] ? chara_name : "-"));
        }
        Say(std::to_string(n_++) + "/" + name + "=" + words);
    }

private:
    void Say(const std::string &text) {
        say_("row: part frame=" + std::to_string(frame_) + " " + part_ + " " + text);
    }
    long long frame_;
    const char *part_;
    void (*say_)(const std::string &);
    int n_ = 0;
};

void PartLines(long long frame, void (*say)(const std::string &)) {
    if (!g_link_row.part_read) {
        g_link_row.part_read = true;
        if (const char *part = std::getenv("DC2_ROW_PART"); part != nullptr &&
            std::sscanf(part, "%31[^:]:%lld:%lld", g_link_row.part, &g_link_row.part_from, &g_link_row.part_to) != 3) {
            g_link_row.part_from = g_link_row.part_to = -1;
        }
    }
    if (frame < g_link_row.part_from || frame > g_link_row.part_to) {
        return;
    }
    PartDump dump(frame, g_link_row.part, say);
    if (!coop::state::VisitWorldPart(g_link_row.part, dump)) {
        say("row: part frame=" + std::to_string(frame) + " " + g_link_row.part + " none");
    }
}

} // namespace

void coop::testhooks::LinkLines(long long tick, void (*say)(const std::string &)) {
    const coop::link::Now now = coop::link::Status();
    if (now.ran && (*now.ran != g_link_row.frame_said || now.total != g_link_row.total_said)) {
        g_link_row.frame_said = *now.ran;
        g_link_row.total_said = now.total;
        char line[120];
        std::snprintf(line, sizeof line, "row: link tick=%lld frame=%lld total=%016llx", tick, static_cast<long long>(*now.ran),
                      static_cast<unsigned long long>(now.total));
        say(line);
        FieldLines(*now.ran, now, say);
        PartLines(*now.ran, say);
    }
    coop::testhooks::TextLines(tick, say); // (the copy's language and the message windows the step reads: text_row.cpp)
    if (now.desync && !g_link_row.desync_said) {
        g_link_row.desync_said = true;
        char line[200];
        std::snprintf(line, sizeof line, "row: link desync frame=%lld part=%s mine=%016llx theirs=%016llx from=%d",
                      static_cast<long long>(now.desync->frame), now.desync->part.c_str(), static_cast<unsigned long long>(now.desync->mine),
                      static_cast<unsigned long long>(now.desync->theirs), now.desync->from.number());
        say(line);
    }
    // The frame's stand for the group (its wait on the link for the others' inputs), apart from the frame's own work.
    if (const long long waited = now.counts.wait_ms - g_link_row.wait_ms_seen; now.linked && waited >= 10) {
        say("row: link wait ms=" + std::to_string(waited) + " tick=" + std::to_string(tick));
    }
    g_link_row.wait_ms_seen = now.linked ? now.counts.wait_ms : g_link_row.wait_ms_seen;
    if (now.offers != g_link_row.offers_said) {
        g_link_row.offers_said = now.offers;
        say("row: link offer tick=" + std::to_string(tick) + " made=" + std::to_string(now.offers) + " from=" + std::to_string(now.offer_from));
    }
    if (now.anchors != g_link_row.anchors_said) {
        g_link_row.anchors_said = now.anchors;
        say("row: link anchor tick=" + std::to_string(tick) + " anchors=" + std::to_string(now.anchors) + " frame=" + std::to_string(now.next - 1));
    }
    if (now.arriving && now.linked && !g_link_row.arrived_said) {
        g_link_row.arrived_said = true;
        g_link_row.arriving_said = true;
        say("row: link arrived tick=" + std::to_string(tick) + " from=" + std::to_string(now.arrived_from) + " pads_from=" + std::to_string(now.arrived_pads));
    }
    if (g_link_row.arriving_said && !now.arriving) {
        g_link_row.arriving_said = false;
        g_link_row.arrived_said = false; // (a copy that comes back arrives again: s7-drop-hold)
        say("row: link arrival over tick=" + std::to_string(tick));
    }
}
