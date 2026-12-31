// snapshot_pages.hpp: the state set sent as the pages the taking copy lacks (s8-page-diff; ported from DC1's snapshot_state.cpp
// coop-pagediff). Jep, 2026-12-18. The giver's page list (its set with each page's bytes replaced by a hash of them, and a hash of
// the whole set) goes first; the taker says which pages it needs, one bit a listed page, against a set of its own taken where it
// stands; the giver sends those pages' bytes; the taker builds the giver's set again byte for byte from the list, its own pages and
// those, and only a set whose whole hash matches is put (SnapshotApplyBytes, unchanged). DC2's set has more beside its pages (the
// own words, the leases, the towns' layouts: snapshot_bytes.cpp), 1.2 MB packed on floor 1: those go the same way, in pieces that end
// where their bytes say, and count as pages below. Game-free: bytes in, bytes out.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace coop::state {

// False: `set` is no state set.
bool SnapshotPageList(const std::vector<unsigned char> &set, std::vector<unsigned char> &list, std::size_t *pages);
// One bit a listed page (bit i % 8 of byte i / 8), on: needed. `own`: a set of this copy's, or empty (every page needed). False: the
// list does not read.
bool SnapshotPageNeed(const std::vector<unsigned char> &list, const std::vector<unsigned char> &own, std::vector<unsigned char> &need, std::size_t *pages,
                      std::size_t *needed);
// The needed pages' bytes, one after another. False: `need` is not of this set's pages.
bool SnapshotPageDiff(const std::vector<unsigned char> &set, const std::vector<unsigned char> &need, std::vector<unsigned char> &diff, std::size_t *pages);
bool SnapshotPageRebuild(const std::vector<unsigned char> &list, const std::vector<unsigned char> &own, const std::vector<unsigned char> &need,
                         const std::vector<unsigned char> &diff, std::vector<unsigned char> &set, std::string &why);

// A set as what differs from an earlier one that both copies hold byte for byte (coop-door-ahead): its list, without the hashes nobody asks by, the pages
// that differ and their bytes, in one piece. SnapshotAfter: the set again from the two; false (why): not of that base, or not whole.
bool SnapshotSince(const std::vector<unsigned char> &set, const std::vector<unsigned char> &base, std::vector<unsigned char> &since, std::size_t *pages,
                   std::size_t *differ);
bool SnapshotAfter(const std::vector<unsigned char> &since, const std::vector<unsigned char> &base, std::vector<unsigned char> &set, std::string &why);

} // namespace coop::state
