// card_row.cpp: the lost-device path taken once, with no card stopped (debug\test\tests\test_card_lost.py; s8-card-hang). Jep,
// 2026-12-16. Test hook only: with DC2_ROW_CARD_LOST unset nothing here runs. At that frame's end the renderer's own thread is
// handed a lost-device result at the renderer's own check, with a made fault record in place of the driver's (Vulkan lets the
// driver be asked only of a device that is really lost). The game ends by its own crash report; the exit code is made 0 at the
// end of it, so the row can tell this end from a crash.
// DC2_ROW_CARD_REFUSED=<c>: copy c's first device is refused by the driver itself (it is asked for an extension no card has).
#include <cstdlib>
#include <filesystem>
#include <string>

#include "coop/lobby/card_lost.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

// CONST: the refusal asked for as the game's units are initialised, since the device is made before any frame. A copy's number is
// the name of the folder its row log lies in (dcq\game.py).
[[maybe_unused]] const bool g_refusal_set = [] {
    const char *copy = std::getenv("DC2_ROW_CARD_REFUSED");
    const char *log = std::getenv("DC2_ROW_LOG");
    const bool  ours = copy != nullptr && log != nullptr && std::filesystem::path(log).parent_path().filename() == copy;
    if (ours) {
        coop::lobby::CardRefuseNext();
    }
    return ours;
}();

} // namespace

void coop::testhooks::CardRowFrame(long long frame) {
    static const long long at = [] { // CONST: the row's environment, read at its first ask
        const char *set = std::getenv("DC2_ROW_CARD_LOST");
        return set != nullptr && *set != 0 ? std::atoll(set) : -1;
    }();
    if (at < 0 || frame != at) {
        return;
    }
    lobby::CardFaultMade({.words = "made fault for the row",
                          .addresses = {{VK_DEVICE_FAULT_ADDRESS_TYPE_READ_INVALID_EXT, 0x1234567000, 0x1000},
                                        {VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_FAULT_EXT, 0xabc0, 0x40}},
                          .vendor = {{"made vendor words", 0x55, 0x66}},
                          .binary = {'m', 'a', 'd', 'e', ' ', 'b', 'i', 'n', 'a', 'r', 'y'}});
    std::atexit([] { std::_Exit(0); });
    gfx::detail::RunOnRenderThread([] { gfx::detail::Check(VK_ERROR_DEVICE_LOST, "vkWaitForFences"); });
}
