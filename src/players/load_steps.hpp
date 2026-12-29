// load_steps.hpp: a routine run in parts, a stack of its own kept between them (body_build.ipp: the game's own SetupMainUnit, whole and unchanged,
// stopped at the files it loads). Game-free. Jep, 2026-12-29. On the thread that calls it, so nothing runs beside the game.
#pragma once

#include <functional>
#include <memory>
#include <optional>

namespace coop {

class StepLoad {
public:
    explicit StepLoad(std::function<int()> routine);
    ~StepLoad(); // (one still under way is told to end: Go(false) till it does)
    StepLoad(const StepLoad &) = delete;
    StepLoad &operator=(const StepLoad &) = delete;
    // On to the next stop. go: what the stop it stands at answers. Its result once it is over; what it throws is thrown here.
    std::optional<int> Go(bool go = true);
    // In the routine: the caller goes on, and the routine from here at the next Go. Whether it is to go on. Outside of one: yes, at once.
    static bool Stop();
    static bool Runs(); // a routine runs in parts now

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace coop
