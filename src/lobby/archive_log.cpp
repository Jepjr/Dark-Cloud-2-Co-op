// archive_log.cpp: what an asset archive's mount tells us, into the game's log (s12-cold-start; recipes 2482, 2483). Jep, 2026-12-27.
// The row test_boot_opens_by_the_directory reads the first line.
#include "coop/core/log_line.hpp"
#include "coop/seam/coop_seam.hpp"

void CoopSeamArchiveOpened(const std::string &archive, std::uint64_t headers_read, std::uint64_t files) {
    coop::LogLine("dataread: %s: %llu of %llu file headers read at the opening\n", archive.c_str(),
                  static_cast<unsigned long long>(headers_read), static_cast<unsigned long long>(files));
}

void CoopSeamArchiveFailed(const std::string &file, const char *why) {
    coop::LogLine("dataread: %s: %s\n", file.c_str(), why);
}
