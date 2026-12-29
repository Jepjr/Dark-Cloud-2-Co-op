// split_view.cpp: this copy as a split screen view (plan.md stage 11, M6; s11-split-ring). Jep, 2026-12-20. With
// DC2_SPLIT=<session> the copy runs offscreen on the real-time clock (CoopSeamClockSet) and puts every picture it shows into the
// session's ring (split\ring.hpp), copied without waiting on it: at each present (CoopSeamPresented, present.cpp NotePresented)
// a copy of the shown image into one of kCopies host buffers is queued behind it on the one queue; a thread of ours waits for
// the oldest's fence and publishes it. Nothing is drawn, no window is made, no game state is read or written.
// DC1's coop_split_view.ipp and recipe K016 (QueueFrameReadback, TakeFrameReadback, PublishFinishedPaneFrames, the held frame of
// DCO-616) kept as they are, but here: their slots are co-op's, on Kazarov's own context (gfx\context.hpp, as lobby\card_lost.cpp),
// so no renderer struct, thread-local or file of Kazarov's grows (plan.md 8.1 R2; DC1's grown thread-local gave a black frame);
// and the publish is our thread's, not the render thread's idle hook (the port holds that hook, main.cpp ShutdownRenderer).
// The pace (s11-split-pace; DC1's SplitViewService, coop_split_view.ipp: one picture a request, at the moment it is served, between
// the game's last two ticks, DCO-494): the reader asks a view for each next picture (split\reader.cpp), and between two ticks the game
// waits for that (CoopSeamPresentAsked, present.cpp BetweenTicks) instead of drawing one picture after another. The wait ends with the
// tick, asked or not: no reader, a slow one or another view's copy ever holds a tick. DC1 serves from its render thread's idle hook;
// a headless copy here has no render thread (main.cpp, RenderThreadMode::Off), its game thread draws.
//   DC2_SPLIT=<session>    this copy is a view of that session's ring (a name of letters and digits)
//   DC2_SPLIT_VIEW=<v>     the window (split_window.cpp) started this copy for that view: a player's game, with its player's controller
//                          and, in the first pane, the window's keys; it takes its pane's size and ends when the window closes or is gone
//   DC2_SPLIT_VERIFY=1     each picture's hash goes with it, for the reader to check (DC1's DC_SPLIT_VERIFY)
// Lines: "split: view <v> of ring <session>: <n> MB, slots of <n> pixels, the real-time clock" at the first picture; at the end
// "split: view <v> shown=<n> published=<n> held=<n> replaced=<n> unqueued=<n> queue_us_max=<n> publish_us_max=<n>";
// each second "split: ticks view=<v> asked=<n> shown=<n> ticks=<n> late_mean_us=<n> late_max_us=<n> (a tick's pump after its own
// deadline) late_ms1=<n> (ticks over 1 ms late) lost=<n> (ticks run two in one pump) wait_over_max_us=<n> waits_over=<n> (a wait for a
// request that ended after its tick's deadline, over 1 ms)".
#include "coop/core/log_line.hpp"
#include "coop/core/stands.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"
#include "coop/split/sound_device.hpp"
#include "coop/present/game_api.hpp"
#include "coop/present/local_games.hpp"
#include "coop/present/pad_speaker.hpp"
#include "coop/present/pane_sound.hpp"
#include "coop/present/present.hpp"
#include "coop/split/local_play.hpp"

#include <windows.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace coop {
namespace {

constexpr long long kLookNs = 250'000; // CONST. DC1's idle hook's sleep: how often a waiting view looks for a request, and its publishing thread for a copy
constexpr long long kHeldLookNs = 100'000; // CONST. DC1's, with a picture held: how often it looks whether the reader took the one before
constexpr int kCopies = 8; // CONST. DC1's kAsyncReadbackSlots: copies on the GPU at once

enum CopyState : std::uint32_t { kFree = 0, kOnGpu = 1, kTaking = 2 };

// One copy's buffer, command buffer and fence (K016's AsyncReadback). state moves kFree -> kOnGpu on the render thread (queued),
// kOnGpu -> kTaking -> kFree on ours (published): each side touches a copy's Vulkan objects only in its own states.
struct Copy {
    gfx::detail::Buffer        buffer;
    VkDeviceSize               size = 0;
    VkCommandBuffer            cmd = VK_NULL_HANDLE;
    VkFence                    fence = VK_NULL_HANDLE;
    std::atomic<std::uint32_t> state{kFree};
    std::uint64_t              order = 0;
    split::FrameTag            tag;
};

// A second of this view's ticks (the game thread's own).
struct TickSecond {
    long long from_ns = 0, asked = 0, shown = 0, ticks = 0, late_us = 0, late_max_us = 0, late_ms1 = 0, lost = 0, wait_over_max_us = 0, waits_over = 0;
};

// LOCAL, lifetime: process. This copy's view of the session's ring: presentation only, never read by the step.
struct SplitView {
    bool                         configured = false;
    bool                         on = false;
    bool                         handed = false; // the first view, of a split window this copy started itself (hand_over.cpp)
    bool                         verify = false;
    bool                         said = false;
    bool                         size_said = false; // (render thread's)
    std::string                  session;
    std::unique_ptr<split::Ring> ring;
    int                          view = -1;
    int                          own_view = -1;     // DC2_SPLIT_VIEW: the view the window started this copy for
    bool                         own_input = false; // ... with a player's own controller and keys (no input script)
    std::uint32_t                pane_w = 0, pane_h = 0; // its pane's size as last taken
    std::uint32_t                keys_seen = 0;
    split::Ring::Keys            keys; // the window's keys as this copy holds them
    bool                         focused = false, ending = false;
    std::int64_t                 window_looked = 0;
    std::array<Copy, kCopies>    copies;
    VkCommandPool                pool = VK_NULL_HANDLE;
    std::uint64_t                order = 0;
    std::uint32_t                seq = 0;
    // the pace (the game thread's): the request being answered, the last one answered, the timer its waits sleep on
    std::uint32_t                asked = 0, answered = 0;
    std::int64_t                 asked_ns = 0, picked_ns = 0;
    HANDLE                       timer = nullptr;
    std::int64_t                 tick_count = -1; // the clock's count at its last pump
    TickSecond                   second;
    std::atomic<bool>            stop{false};
    std::atomic<bool>            running{false};
    // ours (the publishing thread's): DCO-616's held picture, the last published
    std::vector<std::uint8_t>    held;
    split::FrameTag              held_tag;
    bool                         holding = false;
    std::uint32_t                published_seq = 0;
    std::atomic<long long>       published{0}, holds{0}, replaced{0}, unqueued{0}, queue_us_max{0}, publish_us_max{0};
};
SplitView g_split;

long long UsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
}

void Max(std::atomic<long long> &to, long long value) {
    long long was = to.load();
    while (value > was && !to.compare_exchange_weak(was, value)) {
    }
}

void Configure() {
    SplitView &s = g_split;
    if (s.configured) {
        return;
    }
    s.configured = true;
    const char *session = std::getenv("DC2_SPLIT");
    s.on = session != nullptr && *session != '\0';
    s.session = s.on ? session : "";
    if (const char *own = std::getenv("DC2_SPLIT_VIEW"); s.on && own != nullptr && *own >= '0' && *own < '0' + split::kViews && own[1] == 0) {
        s.own_view = *own - '0';
    }
    const char *verify = std::getenv("DC2_SPLIT_VERIFY");
    s.verify = verify != nullptr && std::strcmp(verify, "1") == 0;
}

// The host barrier after a copy (the copy's writes made visible to the host before its fence): Vulkan's, as readback.cpp's.
void ToHost(VkCommandBuffer cmd) {
    VkMemoryBarrier2 barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dependency = {};
    dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd, &dependency);
}

// On the render thread, outside a frame: a copy of the image just shown into a free copy's buffer, submitted, waiting for
// nothing (K016 QueueFrameReadback). False: every copy is still on the GPU or being published (this picture is not).
bool Queue(SplitView &s, const split::FrameTag &shown) {
    using namespace gfx::detail;
    Copy *copy = nullptr;
    for (Copy &c : s.copies) {
        if (c.state.load() == kFree) {
            copy = &c;
            break;
        }
    }
    if (copy == nullptr) {
        return false;
    }
    SubmitUploadsAndWait(); // (a texture upload recorded outside a frame goes first, as ReadImage's one-shot has it)
    Image             &image = g.presented_display ? g.display_color : PreviousMainColor();
    const VkDeviceSize size = static_cast<VkDeviceSize>(image.width) * image.height * 4;
    if (size == 0 || size > s.ring->SlotBytes()) {
        if (!s.size_said) { // (once: every picture after it is counted as unqueued)
            s.size_said = true;
            coop::LogLine("split: view %d: a picture of %ux%u is larger than the ring's slot of %llu pixels (the largest display): not published",
                          s.view, image.width, image.height, static_cast<unsigned long long>(s.ring->SlotBytes() / 4));
        }
        return false;
    }
    if (copy->size != size) {
        if (copy->buffer.buffer != VK_NULL_HANDLE) {
            DestroyBuffer(copy->buffer);
        }
        copy->buffer = CreateBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        copy->size = size;
    }
    if (s.pool == VK_NULL_HANDLE) {
        VkCommandPoolCreateInfo pool = {};
        pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool.queueFamilyIndex = g.queue_family;
        Check(vkCreateCommandPool(g.device, &pool, nullptr, &s.pool), "vkCreateCommandPool");
    }
    if (copy->cmd == VK_NULL_HANDLE) {
        VkCommandBufferAllocateInfo allocate = {};
        allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocate.commandPool = s.pool;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 1;
        Check(vkAllocateCommandBuffers(g.device, &allocate, &copy->cmd), "vkAllocateCommandBuffers");
        VkFenceCreateInfo fence = {};
        fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        Check(vkCreateFence(g.device, &fence, nullptr, &copy->fence), "vkCreateFence");
    }
    Check(vkResetFences(g.device, 1, &copy->fence), "vkResetFences");
    Check(vkResetCommandBuffer(copy->cmd, 0), "vkResetCommandBuffer");
    VkCommandBufferBeginInfo begin = {};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(copy->cmd, &begin), "vkBeginCommandBuffer");
    Transition(copy->cmd, image, TransferSrc());
    VkBufferImageCopy region = {};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {image.width, image.height, 1};
    vkCmdCopyImageToBuffer(copy->cmd, image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, copy->buffer.buffer, 1, &region);
    ToHost(copy->cmd);
    ToRest(copy->cmd, image);
    Check(vkEndCommandBuffer(copy->cmd), "vkEndCommandBuffer");
    VkCommandBufferSubmitInfo command = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, nullptr, copy->cmd, 0};
    VkSubmitInfo2             submit = {};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &command;
    Check(vkQueueSubmit2(g.queue, 1, &submit, copy->fence), "vkQueueSubmit2");
    copy->tag = shown;
    copy->tag.queued_ns = split::NowNs();
    copy->tag.depth = 1;
    for (const Copy &c : s.copies) {
        copy->tag.depth += c.state.load() == kOnGpu ? 1u : 0u;
    }
    copy->tag.width = image.width;
    copy->tag.height = image.height;
    copy->order = ++s.order;
    copy->state.store(kOnGpu);
    return true;
}

void Publish(SplitView &s, const split::FrameTag &tag, const std::uint8_t *pixels) {
    const auto start = std::chrono::steady_clock::now();
    s.ring->Publish(s.view, tag, pixels);
    s.published_seq = tag.seq;
    s.published++;
    Max(s.publish_us_max, UsSince(start));
}

// A sleep of ns on a timer of the caller's own (made at its first), the system's 1 ms steps not in its way.
void Rest(HANDLE &timer, long long ns) {
    if (timer == nullptr) {
        timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    }
    if (timer == nullptr) {
        Sleep(1);
        return;
    }
    LARGE_INTEGER relative;
    relative.QuadPart = -ns / 100;
    SetWaitableTimer(timer, &relative, 0, nullptr, nullptr, FALSE);
    WaitForSingleObject(timer, 2);
}

// Ours: each finished copy, oldest first, published once (a picture never after a newer one); one the reader has not caught up
// with is held, a newer replacing it (DCO-616), and published once the reader took the one before (K016 TakeFrameReadback,
// coop_split_view.ipp PublishFinishedPaneFrames). Waits on the fences, nothing else.
void Publishing() {
    SplitView &s = g_split;
    using gfx::detail::g;
    HANDLE look = nullptr; // (this thread's timer)
    while (!s.stop.load()) {
        const bool taken = s.ring->TakenSeq(s.view) >= s.published_seq;
        if (s.holding && taken) {
            s.holding = false;
            Publish(s, s.held_tag, s.held.data());
        }
        Copy *oldest = nullptr;
        for (Copy &c : s.copies) {
            if (c.state.load() == kOnGpu && (oldest == nullptr || c.order < oldest->order)) {
                oldest = &c;
            }
        }
        if (oldest == nullptr) {
            Rest(look, s.holding ? kHeldLookNs : kLookNs);
            continue;
        }
        if (oldest->tag.reached_ns == 0) {
            oldest->tag.reached_ns = split::NowNs();
        }
        if (vkWaitForFences(g.device, 1, &oldest->fence, VK_TRUE, s.holding ? kHeldLookNs : 2'000'000) != VK_SUCCESS) {
            continue; // (the stop and the held picture are looked at again)
        }
        oldest->state.store(kTaking);
        const std::uint8_t *pixels = oldest->buffer.memory.mapped;
        split::FrameTag     tag = oldest->tag;
        tag.carded_ns = split::NowNs();
        if (s.verify) {
            tag.hash = split::Hash(pixels, static_cast<std::size_t>(oldest->size));
        }
        if (!s.holding && s.ring->TakenSeq(s.view) >= s.published_seq) {
            tag.ready_ns = split::NowNs();
            Publish(s, tag, pixels);
        } else {
            s.replaced += s.holding ? 1 : 0;
            s.holds++;
            s.holding = true;
            s.held.assign(pixels, pixels + oldest->size);
            tag.ready_ns = split::NowNs();
            s.held_tag = tag;
        }
        oldest->state.store(kFree);
    }
    if (look != nullptr) {
        CloseHandle(look);
    }
    s.running.store(false);
}

// The view's copy's memory on the card: what the driver says this process uses of the card's own heaps (VK_EXT_memory_budget, a
// question to the physical device: nothing of the renderer's device is changed), -1 where the driver has no answer.
int CardMemoryMb() {
    using gfx::detail::g;
    std::uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(g.physical_device, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> has(count);
    vkEnumerateDeviceExtensionProperties(g.physical_device, nullptr, &count, has.data());
    if (std::none_of(has.begin(), has.end(), [](const VkExtensionProperties &e) { return std::strcmp(e.extensionName, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME) == 0; })) {
        return -1;
    }
    VkPhysicalDeviceMemoryBudgetPropertiesEXT budget = {};
    budget.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT;
    VkPhysicalDeviceMemoryProperties2 memory = {};
    memory.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2;
    memory.pNext = &budget;
    vkGetPhysicalDeviceMemoryProperties2(g.physical_device, &memory);
    VkDeviceSize used = 0;
    for (std::uint32_t i = 0; i < memory.memoryProperties.memoryHeapCount; i++) {
        used += (memory.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0 ? budget.heapUsage[i] : 0;
    }
    return static_cast<int>(used >> 20);
}

// This copy's part of the ring, once: its view there, and the word other modules ask (split::ThisPane).
bool OpenRing(SplitView &s) {
    if (s.ring != nullptr || s.said) {
        return s.ring != nullptr;
    }
    s.said = true;
    split::Ring::Refused why = split::Ring::Refused::kNone;
    std::uint64_t        theirs = 0;
    const std::uint64_t  pixels = split::SlotPixelsWanted();
    const auto           pid = static_cast<std::uint32_t>(GetCurrentProcessId());
    s.ring = split::Ring::Open(s.session, pixels, &why, &theirs);
    if (s.ring != nullptr) {
        s.view = s.own_view < 0 ? s.ring->Claim(pid) : s.ring->ClaimView(s.own_view, pid) ? s.own_view : -1;
    }
    if (s.view < 0) {
        LogLine("split: no view of ring %s (%s; slots of %llu pixels here, %llu there): this copy shows its pictures to no one",
                s.session.c_str(), s.ring == nullptr ? split::Ring::Why(why) : "every view's copy is live",
                static_cast<unsigned long long>(pixels), static_cast<unsigned long long>(theirs / 4));
        s.ring.reset();
        return false;
    }
    split::SetThisPane({s.ring.get(), s.view});
    LogLine("split: view %d of ring %s: %zu MB, slots of %llu pixels, the real-time clock", s.view, s.session.c_str(), s.ring->Bytes() >> 20,
            static_cast<unsigned long long>(s.ring->SlotBytes() / 4));
    return true;
}

// The window's keys as this copy's own key events (DC1 ApplyForwardedKeys): Kazarov reads its keyboard from events alone.
void TakeKeys(SplitView &s) {
    split::Ring::Keys now;
    if (!s.ring->TakeKeys(s.view, s.keys_seen, now)) {
        return;
    }
    int changed = 0;
    for (int k = 0; k < 512; k++) {
        const std::uint32_t bit = 1u << (k % 32);
        if (((now.bits[k / 32] ^ s.keys.bits[k / 32]) & bit) == 0) {
            continue;
        }
        changed++;
        const bool down = (now.bits[k / 32] & bit) != 0;
        SDL_Event  event{};
        event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.timestamp = SDL_GetTicksNS();
        event.key.windowID = SDL_GetWindowID(WindowHandle());
        event.key.scancode = static_cast<SDL_Scancode>(k);
        event.key.mod = static_cast<SDL_Keymod>(now.mod);
        event.key.key = SDL_GetKeyFromScancode(event.key.scancode, event.key.mod, false);
        event.key.down = down;
        SDL_PushEvent(&event);
    }
    s.keys = now;
    if (!s.focused) { // (a test's key: a player's come with the window in front, and are not said)
        LogLine("split: view %d takes %d key changes from the window", s.view, changed);
    }
}

// Each pump: the pane's size, the window's keys and focus, and its end.
void TakePane(SplitView &s) {
    std::uint32_t      width = 0, height = 0;
    const std::int64_t now = split::NowNs();
    int                real_w = 0, real_h = 0;
    if (s.handed && now - s.window_looked >= 250'000'000 && SDL_GetWindowSizeInPixels(WindowHandle(), &real_w, &real_h)) {
        s.pane_w = static_cast<std::uint32_t>(real_w); // (a window that was fullscreen may take its pane's size late: asked again)
        s.pane_h = static_cast<std::uint32_t>(real_h);
    }
    if (!OwnWindowStands() && s.ring->PaneSize(s.view, width, height) && (width != s.pane_w || height != s.pane_h)) {
        s.pane_w = width;
        s.pane_h = height;
        int was_w = 0, was_h = 0;
        SDL_GetWindowSizeInPixels(WindowHandle(), &was_w, &was_h);
        if (static_cast<std::uint32_t>(was_w) != width || static_cast<std::uint32_t>(was_h) != height) { // (its event makes the renderer's targets again)
            const bool ok = SDL_SetWindowSize(WindowHandle(), static_cast<int>(width), static_cast<int>(height));
            LogLine("split: view %d's pane is now %ux%u (was %dx%d)%s%s", s.view, width, height, was_w, was_h, ok ? "" : ": not taken: ",
                    ok ? "" : SDL_GetError());
        }
    }
    s.focused = s.ring->Focused();
    TakeKeys(s);
    if (s.ending || now - s.window_looked < 250'000'000) {
        return;
    }
    s.window_looked = now;
    // A copy the window started has no window to go back to (DC1's DCO-311 had one): it ends as a closed window does.
    const bool gone = s.own_view >= 0 && s.ring->WindowPid() != 0 && split::Ended(s.ring->WindowPid());
    if (s.own_view >= 0 && (s.ring->Closing() || gone)) {
        s.ending = true;
        LogLine("split: view %d ends: the window %s", s.view, gone ? "is gone" : "closes");
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    }
}

// SDL drops a controller's presses while no window of this copy's is in front, and a pane's own never is, unless its hint says otherwise: said here
// for a lone game and a pane alike (split\panes.hpp has the rule). A player's own SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS stands over it.
// The keyboard and mouse go by the window in front, as before. A Multiwindow player's copy opens its own player's controller alone: always heard.
void HearPads(const SplitView &s) {
    if (SDL_WasInit(SDL_INIT_GAMEPAD) != 0 && !split::HandedSeat() && (s.ring == nullptr || split::OwnSplit())) { // (a copy that seats players: local_seats.cpp)
        SDL_Window *const own = WindowHandle();
        split::PadClaims().SayFront(GetCurrentProcessId(), s.on && s.ring != nullptr ? s.focused : own != nullptr && SDL_GetKeyboardFocus() == own);
    }
    // LOCAL, lifetime: process. This copy's row among the players' copies on this PC, and its last look at the rows.
    static struct { std::unique_ptr<split::PadCopies> copies; std::int64_t looked = 0; bool more_windows = false; } here;
    if (SDL_WasInit(SDL_INIT_GAMEPAD) == 0 || split::OwnWindowSeat()) { // (a test's copy opens no controller)
        return;
    }
    const bool         pane = s.on && s.ring != nullptr;
    const std::int64_t now = split::NowNs();
    if (here.copies == nullptr || now - here.looked >= 500'000'000) {
        here.looked = now;
        if (here.copies == nullptr) {
            here.copies = std::make_unique<split::PadCopies>();
        }
        here.more_windows = here.copies->MoreWindows(GetCurrentProcessId(), split::PadClaims().Family());
    }
    const bool hears = split::HearsPads(pane && s.focused, here.more_windows); // (a lone game's window in front needs no hint)
    if (hears != SDL_GetHintBoolean(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, false) &&
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, hears ? "1" : "0")) {
        LogLine("coop: controllers with another program in front: %s", hears ? "heard" : "not heard");
    }
}

// The clock's pump hook, first of its hooks, so the moment is the tick's own pump: how late each tick ran after its deadline, whatever
// held it (the game's own work, a picture, a wait), and a line a second.
void TickPumped() {
    SplitView         &s = g_split;
    TickSecond        &second = s.second;
    const std::int64_t count = ClockTickCount();
    HandOverStep();
    if (split::ThisCopyEnds() && !s.ending) {
        s.ending = true;
        LogLine("split: this copy was started for a seat that is given up: it closes%s", s.ring != nullptr ? ", its pane leaves the window" : "");
        if (s.ring != nullptr) {
            s.ring->Ending(s.view, split::NowNs()); // (the others get its space now: split_window.cpp Gone)
        }
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    }
    if (s.ring != nullptr && s.on) {
        TakePane(s);
    }
    HearPads(s);
    if (s.ring == nullptr || !s.on || count == s.tick_count) {
        return;
    }
    const std::int64_t passed = s.tick_count < 0 ? 1 : count - s.tick_count;
    s.tick_count = count;
    const auto late_us = static_cast<long long>((ClockTickFraction() + static_cast<double>(passed - 1)) * 1e6 / std::max(1.0, ClockTickRate()));
    second.ticks += passed;
    second.late_us += late_us;
    second.late_max_us = std::max(second.late_max_us, late_us);
    second.late_ms1 += late_us > 1000 ? 1 : 0;
    second.lost += passed - 1;
    const std::int64_t now = split::NowNs();
    if (second.from_ns == 0) {
        second.from_ns = now;
    } else if (now - second.from_ns >= 1'000'000'000) {
        s.ring->CardMemory(s.view, CardMemoryMb());
        LogLine("split: ticks view=%d asked=%lld shown=%lld ticks=%lld late_mean_us=%lld late_max_us=%lld late_ms1=%lld lost=%lld "
                "wait_over_max_us=%lld waits_over=%lld",
                s.view, second.asked, second.shown, second.ticks, second.late_us / std::max(1ll, second.ticks - second.lost), second.late_max_us,
                second.late_ms1, second.lost, second.wait_over_max_us, second.waits_over);
        second = TickSecond{};
        second.from_ns = now;
    }
}

} // namespace

split::Ring *SplitViewRing() {
    Configure();
    return g_split.ring.get();
}

int SplitViewIndex() { return g_split.view; }

bool BecomeView(const std::string &session) {
    SplitView &s = g_split;
    Configure();
    s.session = session;
    s.own_view = 0;
    s.said = s.size_said = false;
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(WindowHandle(), &width, &height);
    split::RoomForWindow(width, height);
    return OpenRing(s);
}

void LeaveView() {
    SplitView &s = g_split;
    split::SetThisPane({});
    s.ring.reset();
    s.view = s.own_view = -1;
    s.said = false;
}

void GoOffscreen() {
    SplitView &s = g_split;
    gfx::detail::StopRenderThread(); // (a view draws on its game's thread, when it is asked: CoopSeamPresentAsked)
    gfx::detail::RunOnRenderThread([] {
        vkDeviceWaitIdle(gfx::detail::g.device);
        gfx::detail::g.offscreen = true; // (its window keeps the last picture it showed)
    });
    gfx::RendererResize();
    // What a player changes on the Display page is the split window's to take (view window_copies.cpp ShareDisplay), never this hidden one's.
    DisplayUseWindow({.set_mode = [](const WindowConfig &asked) {
                          WindowModeResult result;
                          result.requested = result.observed = {asked.fullscreen, asked.width, asked.height};
                          return result;
                      },
                      .current_mode = [](WindowMode &) { return false; },
                      .take_event = [] { return false; }});
    _putenv_s("DC2_SPLIT", s.session.c_str()); // (view sound_share.cpp: one of a window's panes)
    s.handed = true;
    s.own_input = SDL_WasInit(SDL_INIT_GAMEPAD) != 0;
    s.on = true;
    LogLine("split: view %d: this copy's picture is the split window's from here", s.view);
}

// A player's game sounds from its first frame, linked or not, though main.cpp gave it a test copy's mixer (rendered from the ticks,
// no device: a pane's title, and its game after a session, were silent). DC2_AUDIO=off keeps that mixer, as any test copy's.
static void PlayAloud() {
    const char *audio = std::getenv("DC2_AUDIO");
    if (audio != nullptr && std::strcmp(audio, "off") == 0) {
        return;
    }
    AudioShutdown();
    if (!AudioInit(false)) {
        AudioInit(true); // (no device here: the ticks render on, for the waits that read a stream's end)
    }
    const char *driver = SDL_GetCurrentAudioDriver();
    LogLine("sound: view %d plays on %s", g_split.view, driver != nullptr ? driver : "no device");
}

} // namespace coop

using coop::g_split;

void CoopSeamClockSet() {
    coop::Configure();
    ClockAddPumpHook(coop::TickPumped); // (every copy may hand its picture over: hand_over.cpp)
    coop::KeepOwnFolder();
    if (std::getenv("DC2_LOCAL_PAD") != nullptr) {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    }
    if (g_split.on) {
        ClockSetUnbounded(false); // (a view is a player's picture: the real-time clock, offscreen as it is)
        if (g_split.own_view >= 0) { // (a player's game, though it has no window: main.cpp took it for a test's)
            g_split.own_input = std::strstr(GetCommandLineA(), "--input") == nullptr;
            PortAutosave = g_split.own_input;
            if (coop::OpenRing(g_split) && g_split.own_input) {
                coop::HearThisPane(); // (first: a controller's speaker opens with the controllers)
                InputInitForRun(false);
                coop::PlayAloud();
            }
        }
    }
}

void CoopSeamPaneSeen(bool *seen, bool wanted) {
    if (coop::split::PaneSeen()) {
        *seen = wanted;
    }
}

bool CoopSeamPresentAsked(long long next_tick_ns) {
    coop::stands::CardMark("a picture between ticks");
    coop::Configure();
    coop::SplitView &s = g_split;
    if (!s.on || (s.ring == nullptr && !s.said)) { // (its first picture opens the ring: shown as the game shows it)
        return true;
    }
    const auto now_ns = [] {
        return static_cast<long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    };
    for (;;) {
        if (s.ring != nullptr) {
            s.ring->Beat(s.view, coop::split::NowNs());
            if (s.asked != s.answered) {
                return true; // (asked and not yet shown: the game's own frame cap held it back)
            }
            if (s.ring->PendingRequest(s.view, s.answered, s.asked, s.asked_ns)) {
                s.second.asked++;
                s.picked_ns = coop::split::NowNs();
                return true;
            }
            s.asked = s.answered;
        }
        const long long left = next_tick_ns - now_ns();
        if (left <= 0) {
            const long long over_us = -left / 1000;
            s.second.wait_over_max_us = std::max(s.second.wait_over_max_us, over_us);
            s.second.waits_over += over_us > 1000 ? 1 : 0;
            return false;
        }
        if (left > 6 * coop::kLookNs) { // (1.5 ms before the tick, the clock's own margin, it looks without sleeping)
            coop::Rest(s.timer, coop::kLookNs);
        } else {
            std::this_thread::yield();
        }
    }
}

void CoopSeamPresented() {
    coop::stands::CardMark("a picture shown");
    coop::Configure();
    coop::SplitView &s = g_split;
    if (!s.on) {
        return;
    }
    if (!s.running.load()) {
        if (s.stop.load() || !coop::OpenRing(s)) {
            return;
        }
        s.running.store(true);
        std::thread(coop::Publishing).detach(); // (stopped by CoopSeamRendererEnding before the device goes)
    }
    s.second.shown++;
    if (s.asked == s.answered) {
        s.ring->Beat(s.view, coop::split::NowNs());
        return; // (shown unasked, a picture of the game's own making: no reader waits for it)
    }
    coop::split::FrameTag shown;
    shown.request = s.asked;
    shown.asked_ns = s.asked_ns;
    shown.picked_ns = s.picked_ns;
    s.answered = s.asked;
    shown.seq = ++s.seq;
    shown.shown_ns = coop::split::NowNs();
    shown.tick_ns = static_cast<std::int64_t>(1e9 / std::max(1.0, ClockTickRate()));
    s.ring->Beat(s.view, shown.shown_ns);
    s.ring->Shown(s.view, shown.seq);
    const auto start = std::chrono::steady_clock::now();
    const bool recording = gfx::detail::RecordingCalls();
    bool       queued = false;
    gfx::detail::RunOnRenderThread([&] {
        if (!recording && !gfx::detail::g.in_frame && gfx::detail::g.device != VK_NULL_HANDLE) { // (DCO-307, 944: never inside a frame)
            queued = coop::Queue(s, shown);
        }
    });
    s.unqueued += queued ? 0 : 1;
    coop::Max(s.queue_us_max, coop::UsSince(start));
}

bool CoopSeamPadOpens(unsigned int joystick) {
    coop::Configure();
    const coop::SplitView &s = g_split;
    const char            *known = SDL_GetGamepadPathForID(joystick);
    const std::string      path = known != nullptr ? known : "";
    if (coop::split::PadHeld(path)) { // (a player's past the first on this PC)
        return false;
    }
    if (const char *own = std::getenv("DC2_LOCAL_PAD"); own != nullptr && *own != '\0') {
        return path == own;
    }
    if (s.own_view <= 0 && !coop::split::HandedSeat() && coop::split::PadElsewhere(path)) { // (another window's of this PC: its player's, or one it seated)
        return false;
    }
    if (s.own_view < 0) {
        return true;
    }
    if (s.own_view == 0 && s.session.starts_with('h')) { // (the host's own: any that is no pane's)
        for (int v = 1; v < coop::split::kViews; v++) {
            if (s.ring != nullptr && !path.empty() && s.ring->Pad(v) == path) {
                return false;
            }
        }
        return true;
    }
    return s.ring != nullptr && !path.empty() && s.ring->Pad(s.view) == path;
}

void CoopSeamPadKept(SDL_Gamepad **pad) {
    if (*pad != nullptr && !CoopSeamPadOpens(SDL_GetGamepadID(*pad))) {
        SDL_CloseGamepad(*pad);
        *pad = nullptr;
    }
}

// LOCAL, lifetime: process. The sound device of this copy's own player's controller (split\sound_device.hpp), looked up twice a second (the game asks
// at every step and sound), and Windows asked for the devices' ids only when a controller or a device came or went.
static struct {
    std::int64_t               looked = 0;
    std::string                there; // the controllers and sound devices at the last look
    std::optional<std::string> device = std::string();
} g_pad_speaker;

bool CoopSeamControllerSpeakerOff(SDL_AudioStream **speaker) {
    auto                  &last = g_pad_speaker;
    const coop::SplitView &s = g_split;
    const bool             pane = s.on && s.own_view >= 0 && s.ring != nullptr;
    const std::int64_t     now = coop::split::NowNs();
    if (last.looked != 0 && now - last.looked < 500'000'000) {
        return !last.device;
    }
    last.looked = now;
    std::optional<std::string> device = std::string(); // (one player on this PC: the first there is, as the game has it)
    if (pane || coop::split::OwnWindowSeat() || !coop::split::LocalGames().empty()) {
        std::vector<coop::split::PadThere>     pads;
        std::vector<coop::split::SpeakerThere> speakers;
        std::vector<std::string>               paths;
        std::string                            there;
        int                                    count = 0;
        SDL_JoystickID                        *ids = SDL_GetGamepads(&count);
        for (int i = 0; ids != nullptr && i < count; i++) {
            const SDL_GamepadType type = SDL_GetRealGamepadTypeForID(ids[i]);
            const char           *path = SDL_GetGamepadPathForID(ids[i]);
            pads.push_back({type == SDL_GAMEPAD_TYPE_PS4 || type == SDL_GAMEPAD_TYPE_PS5, CoopSeamPadOpens(ids[i]), ""});
            paths.push_back(path != nullptr ? path : "");
            there += paths.back() + (pads.back().own ? "|own\n" : "\n");
        }
        SDL_free(ids);
        SDL_AudioDeviceID *devices = SDL_GetAudioPlaybackDevices(&count);
        for (int i = 0; devices != nullptr && i < count; i++) {
            const char *name = SDL_GetAudioDeviceName(devices[i]);
            there += std::to_string(devices[i]) + (name != nullptr ? name : "") + "\n";
        }
        SDL_free(devices);
        if (there == last.there) {
            return !last.device;
        }
        last.there = there;
        if (std::any_of(pads.begin(), pads.end(), [](const coop::split::PadThere &pad) { return pad.playstation && pad.own; })) {
            speakers = coop::SpeakersThere();
            for (std::size_t i = 0; i < pads.size(); i++) {
                pads[i].container = pads[i].playstation ? coop::PadContainer(paths[i]) : "";
            }
        }
        device = coop::split::OwnControllersSpeaker(pads, speakers);
    } else {
        last.there.clear();
    }
    if (device == last.device) {
        return !device;
    }
    coop::LogLine("sound: the controller's own speaker: %s", !device ? "none is this player's" : device->empty() ? "the first there is" : device->c_str());
    if (*speaker != nullptr && !device) {
        SDL_SetAudioStreamGain(*speaker, 0.0f); // (open still: a line that plays there runs to its end, which the game waits for)
    } else if (*speaker != nullptr) {
        SDL_DestroyAudioStream(*speaker); // (it may be another controller's: found again now)
        *speaker = nullptr;
        SDL_QuitSubSystem(SDL_INIT_AUDIO); // (the start it was opened under: controller_speaker.cpp EnsureOpen)
    }
    last.device = device;
    return !device;
}

bool CoopSeamControllerSpeakerNot(const char *name) {
    const auto &own = g_pad_speaker;
    return own.device && !own.device->empty() && *own.device != name;
}

void CoopSeamRendererEnding() {
    coop::SplitView &s = g_split;
    if (s.ring == nullptr) {
        return;
    }
    if (s.own_view >= 0) {
        s.ring->Ending(s.view, coop::split::NowNs()); // (the window gives its pane away now, not when its process is gone)
    }
    s.stop.store(true);
    for (int i = 0; i < 1000 && s.running.load(); i++) {
        Sleep(1);
    }
    coop::LogLine("split: view %d shown=%u published=%lld held=%lld replaced=%lld unqueued=%lld queue_us_max=%lld publish_us_max=%lld", s.view,
                  s.seq, s.published.load(), s.holds.load(), s.replaced.load(), s.unqueued.load(), s.queue_us_max.load(), s.publish_us_max.load());
    gfx::detail::RunOnRenderThread([&] {
        using namespace gfx::detail;
        for (coop::Copy &c : s.copies) {
            if (c.fence != VK_NULL_HANDLE) {
                vkWaitForFences(g.device, 1, &c.fence, VK_TRUE, 1'000'000'000);
                vkDestroyFence(g.device, c.fence, nullptr);
                c.fence = VK_NULL_HANDLE;
            }
            if (c.buffer.buffer != VK_NULL_HANDLE) {
                DestroyBuffer(c.buffer);
            }
        }
        if (s.pool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(g.device, s.pool, nullptr);
            s.pool = VK_NULL_HANDLE;
        }
    });
}
