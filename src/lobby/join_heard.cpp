// join_heard.cpp: the host's verdict on the joiner's ask, in plain words (join.hpp). Jep, 2026-12-09. Its own unit: the
// title's rows (view) reach join.cpp alone, never the refusal's reason reader (hello_refusal.cpp).
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"

namespace coop::lobby {
namespace {

// The join's words: "Joined <host>.", then the host's step settings this copy plays with for the session (Verdict::settings: "You
// play with the host's More monsters: On (yours: Off)."), as DC1 told its joiner the host's options (DCO-26).
std::string JoinedWords(const session::Verdict &verdict) {
    return "Joined " + Join().typed + "." + (verdict.settings.empty() ? "" : "\n" + verdict.settings);
}

} // namespace

void JoinHeard(const session::Verdict &verdict) {
    HelloRefused(verdict);
    if (verdict.same()) {
        JoinAnswered(JoinStage::kSame, JoinedWords(verdict));
        return;
    }
    JoinAnswered(JoinStage::kRefused, session::RefusalWords(verdict));
}

} // namespace coop::lobby
