// log_link.hpp: each copy's log on the other copies' PCs, by this copy's link (session\partner_log.hpp; DCO2-NEW-coop-s7-partner-log;
// DC1 coop_partnerlog). Jep, 2026-12-15. The link calls it each frame, and as it closes.
#pragma once

#include "coop/transport/socket.hpp"
#include "coop/wire/datagram.hpp"

namespace coop::link {

// Each main frame's pad read, linked, arriving or apart (DC1 PartnerLogTick): on an Endpoint's first frame the copies' logs go on
// by it, then this copy's log's next pieces are sent. No Endpoint: nothing.
void LogLinkFrame(transport::Endpoint *endpoint, wire::PlayerSet own);
// The link closes, its leave said and before its Endpoint goes: the logs off it at once, whatever file is being made. `ending`,
// the process ends (no frame waits): what came is written and the logs' thread joined (DC1 PartnerLogStop, at netplay's exit).
void LogLinkClose(bool ending);
// A test's slow disk (testhooks log_row.cpp DC2_LOG_ROW=make:<c>:<ms>): partner-log.txt's making takes `ms` more; before the
// first link opens.
void SlowLogFileForTest(long long ms);

} // namespace coop::link
