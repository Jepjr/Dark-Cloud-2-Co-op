// lockstep.cpp: one group's lockstep on the game's frame (lockstep.hpp). Jep, 2026-12-09.
#include "coop/session/lockstep.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>
#include <numeric>
#include <thread>

#include "coop/core/switches.hpp"
#include "coop/session/desync_files.hpp"
#include "coop/session/rest_word.hpp"
#include "coop/session/frame_room.hpp"
#include "coop/transport/socket.hpp"
#include "coop/core/log_line.hpp"

namespace coop::session {
namespace {

constexpr int kLastWords = 3;  // a copy's last message at its end, sent this many times (one in ten lost: one in a thousand)
// The twins silent-gone and apart-waits (switches.inc): the gone rule from silence alone, as before s7-drop-hold's port of DC1's.
constexpr long long kOldSilentMs = 3000;

std::uint64_t SumOfParts(const std::vector<std::uint64_t> &parts) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (std::uint64_t part : parts) {
        for (int i = 0; i < 8; ++i) {
            h = (h ^ ((part >> (8 * i)) & 0xFFu)) * 0x100000001B3ull;
        }
    }
    return h;
}

void WriteInput(wire::Writer &w, const FrameInput &input) {
    w.put(input.buttons);
    w.bytes(input.stick, sizeof input.stick);
    w.put(input.yaw);
    w.put(input.eye_reverse);
    for (float axis : input.eye_pos) {
        w.put(axis);
    }
    for (float axis : input.eye_ref) {
        w.put(axis);
    }
    for (float axis : input.walk) {
        w.put(axis);
    }
    for (float axis : input.look) {
        w.put(axis);
    }
    w.bytes(input.look_stick, sizeof input.look_stick);
    w.put(input.trade);
    w.put(input.trade_chr);
    w.put(input.held);
    w.put(input.pose);
}

FrameInput ReadInput(wire::Reader &r) {
    FrameInput input;
    input.buttons = r.take<std::uint32_t>("buttons");
    for (std::uint8_t &axis : input.stick) {
        axis = r.take<std::uint8_t>("stick");
    }
    input.yaw = r.take<float>("yaw");
    r.fits(std::isfinite(input.yaw), "yaw", 0);
    input.eye_reverse = r.within(r.take<std::int8_t>("eye_reverse"), 0, 1, "eye_reverse"); // (the options menu's two rows, menuop.cpp)
    for (float &axis : input.eye_pos) {
        axis = r.take<float>("eye_pos");
        r.fits(std::isfinite(axis), "eye_pos", 0);
    }
    for (float &axis : input.eye_ref) {
        axis = r.take<float>("eye_ref");
        r.fits(std::isfinite(axis), "eye_ref", 0);
    }
    for (float &axis : input.walk) { // (the port's keyboard movement: each axis -1, 0 or 1, a diagonal scaled to length 1)
        axis = r.take<float>("walk");
        r.fits(std::isfinite(axis) && axis >= -1.0f && axis <= 1.0f, "walk", 0);
    }
    for (float &axis : input.look) {
        axis = r.take<float>("look");
        r.fits(std::isfinite(axis) && std::fabs(axis) <= kMaxLook, "look", 0);
    }
    for (std::uint8_t &axis : input.look_stick) {
        axis = r.take<std::uint8_t>("look_stick");
    }
    input.trade = r.index(r.take<std::uint8_t>("trade"), kTradeSays, "trade");
    input.trade_chr = r.within(r.take<std::int16_t>("trade_chr"), -1, 255, "trade_chr");
    input.held = r.within(r.take<std::uint8_t>("held"), 0, kHeldAll | kHeldAway, "held");
    input.pose = r.within(r.take<std::int8_t>("pose"), -1, kPoseSlots - 1, "pose");
    return input;
}

} // namespace

void WriteFrameInput(wire::Writer &w, const FrameInput &input) {
    WriteInput(w, input);
}
FrameInput ReadFrameInput(wire::Reader &r) {
    return ReadInput(r);
}
std::size_t FrameInputBytes() {
    return kInputBytes;
}

FrameInput AtRest(const FrameInput &last) {
    FrameInput rest;
    rest.yaw = last.yaw;
    rest.eye_reverse = last.eye_reverse;
    rest.held = kHeldAway;
    std::copy(std::begin(last.eye_pos), std::end(last.eye_pos), std::begin(rest.eye_pos));
    std::copy(std::begin(last.eye_ref), std::end(last.eye_ref), std::begin(rest.eye_ref));
    return rest;
}

long long Lockstep::NowMs() const {
    return endpoint_.Now(); // (its Endpoint's clock: the system's, or a test's one clock for every copy of a case)
}

#include "coop/session/lockstep_words.ipp"

#include "coop/session/lockstep_send.ipp"
#include "coop/session/lockstep_frames.ipp"

#include "coop/session/lockstep_hold_word.ipp"

#include "coop/session/lockstep_verdict.ipp"

#include "coop/session/lockstep_start.ipp"

#include "coop/session/lockstep_tick.ipp"

#include "coop/session/lockstep_leave.ipp"

#include "coop/session/lockstep_drops.ipp"
#include "coop/session/lockstep_cut.ipp"

} // namespace coop::session
