// log_link.cpp: the copies' logs by this copy's link (log_link.hpp). Jep, 2026-12-15.
#include "coop/link/log_link.hpp"

#include <chrono>
#include <cstdlib>
#include <thread>
#include <utility>

#include "coop/lobby/lobby.hpp"
#include "coop/session/partner_log.hpp"
#include "coop/state/anchor.hpp"

namespace coop::link {
namespace {

// LOCAL, lifetime: process. The copies' logs, made at the first linked frame and kept to the process's end, as DC1's: a game that
// links again goes on in the same run of its log and the same partner-log.txt, and nothing held is sent twice. Never deleted:
// a static object's end would race the link's own last close (link.cpp CloseAtStaticEnd). Its thread is joined at the last close
// of a process that ends linked, else by EndLogs.
session::CopyLogs *g_logs = nullptr;
long long          g_make_ms = 0; // LOCAL, lifetime: process. A test's slow making of partner-log.txt

// The process ends with no link open (a close before it left the thread writing, or waiting for the next link). Set at the first
// linked frame, so after the link's own exit handler (link.cpp Open), it runs before that one: linked, it leaves the work to the
// link's close, whose leave comes first.
void EndLogs() {
    if (g_logs != nullptr && g_logs->Attached() == nullptr) {
        g_logs->Stop();
    }
}

} // namespace

void LogLinkFrame(transport::Endpoint *endpoint, wire::PlayerSet own) {
    if (endpoint == nullptr) {
        return;
    }
    if (g_logs == nullptr) {
        session::CopyLogs::Settings settings;
        settings.log = lobby::SessionLogFile();
        // (beside this copy's own log, as DC1's lay: what a player sends is in one folder, and nothing of ours among the save slots)
        settings.folder = settings.log.empty() ? state::SaveFolder() : settings.log.parent_path();
        if (g_make_ms > 0) {
            settings.making = [ms = g_make_ms] { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
        }
        g_logs = new session::CopyLogs(std::move(settings));
        std::atexit(EndLogs);
    }
    if (g_logs->Attached() != endpoint) {
        g_logs->Attach(*endpoint, own);
    }
    g_logs->Frame();
}

void LogLinkClose(bool ending) {
    if (g_logs == nullptr) {
        return;
    }
    if (ending) {
        g_logs->Stop();
    } else {
        g_logs->Detach();
    }
}

void SlowLogFileForTest(long long ms) {
    g_make_ms = ms;
}

} // namespace coop::link
