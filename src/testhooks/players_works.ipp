std::string NameSaid(const char *name, std::size_t size) {
    std::string said;
    for (std::size_t i = 0; i < size && name[i] != 0; ++i) {
        said += name[i] > ' ' && name[i] < 0x7F && name[i] != ';' && name[i] != ':' && name[i] != '/' ? name[i] : '_';
    }
    return said.empty() ? "-" : said;
}

// The name's page while it is up: " entry=<its mode>/<0 its buttons, 1 its letters>/<the button>/<its message>/<the name as typed>".
std::string EntryOf() {
    if (NameRegiMenuPtr == nullptr) {
        return "";
    }
    const CNameRegiMenu &entry = *NameRegiMenuPtr;
    return " entry=" + std::to_string(entry.mode) + "/" + std::to_string(entry.key_arg_no) + "/" + std::to_string(entry.command_pos) + "/" + std::to_string(entry.message_type) + "/" +
           NameSaid(entry.name, sizeof entry.name);
}

