// card_lost.cpp: a lost graphics device says why (DCO2-NEW-coop-s8-card-hang). Jep, 2026-12-16.
// Kazarov ends the game on a lost device with the failed call's name and number alone, so a hang on a player's card left nothing
// to find its cause by. Where the card offers VK_EXT_device_fault the device is made with it, and its one question is asked once
// the device is lost. A device refused with it is made as before, without it: an aid never keeps a game from starting. What it says goes into the game's own fatal message, which the port writes to its log whole and to the
// crash report (report.txt holds its first 1023 bytes, so the driver's own words stand first). The game still ends as it did: nothing
// is waited for, tried again or drawn another way. A card that also offers the driver's binary record is asked for it too (a
// maker's tool reads it), and it is written beside report.txt, in this run's own crash folder: nothing sends it anywhere.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/stands.hpp"
#include "coop/core/switches.hpp"
#include "coop/lobby/card_lost.hpp"
#include "coop/lobby/game_api.hpp"
#include "coop/seam/coop_seam.hpp"

namespace {

using coop::lobby::CardFault;
using gfx::detail::g;

constexpr std::uint32_t kMostEntries = 16; // of each list the driver keeps
constexpr std::size_t   kMostBinary = 16u << 20; // of the driver's binary record; past it, its first bytes
constexpr const char   *kBinaryName = "card-fault.bin";

// One frame handed to the card: what it held.
struct SentFrame {
    std::uint64_t serial = 0, list = 0, bytes = 0;
    std::uint32_t meshes = 0, flat = 0, passes = 0;
    bool          between = false; // drawn between two steps of the game, for the screen alone
};

// LOCAL, lifetime: process. This copy's card: written as its device is made and as each frame is sent, read once it is lost.
struct Card {
    VkPhysicalDeviceFaultFeaturesEXT                   ask = {}; // linked into the device's features
    bool                                               offered = false;
    bool                                               refused = false; // the device was refused with it, and made without
    VkDeviceCreateInfo                                *making = nullptr; // Kazarov's, while it makes the device with it
    const void                                        *features = nullptr;   // what it had linked before ours
    std::vector<const char *>                          extensions;          // its list, and ours at the end
    std::string                                        name; // the card, its driver and the driver's version
    std::array<SentFrame, gfx::detail::kFramesInFlight> sent = {};
    bool                                               made = false; // a row's record stands in for the driver's
    CardFault                                          fault;
};
Card g_card;

// LOCAL, lifetime: process. A row's: the next device is asked for with an extension no card has, so the driver refuses it. Set
// before main (a test hook's own start), so it stands apart from the block above, which is made then.
constinit bool g_refuse_next = false;

bool Offers(const char *name) {
    std::uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(g.physical_device, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> all(count);
    vkEnumerateDeviceExtensionProperties(g.physical_device, nullptr, &count, all.data());
    return std::ranges::any_of(all, [name](const VkExtensionProperties &one) { return std::strcmp(one.extensionName, name) == 0; });
}

const char *KindWords(int kind) {
    switch (kind) {
        case VK_DEVICE_FAULT_ADDRESS_TYPE_READ_INVALID_EXT:
            return "bad read at";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_WRITE_INVALID_EXT:
            return "bad write at";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_EXECUTE_INVALID_EXT:
            return "bad execute at";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_UNKNOWN_EXT:
            return "shader at";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_INVALID_EXT:
            return "shader at a bad address";
        case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_FAULT_EXT:
            return "faulting shader at";
        default:
            return "no kind, at";
    }
}

// The driver's record, or why there is none.
std::string AskDriver(CardFault *fault) {
    if (!g_card.offered || g_card.refused) {
        return g_card.refused ? "the device refused the fault record" : "this card offers no fault record";
    }
    const auto ask = reinterpret_cast<PFN_vkGetDeviceFaultInfoEXT>(vkGetDeviceProcAddr(g.device, "vkGetDeviceFaultInfoEXT"));
    if (ask == nullptr) {
        return "the driver has no vkGetDeviceFaultInfoEXT";
    }
    VkDeviceFaultCountsEXT counts = {};
    counts.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT;
    if (const VkResult result = ask(g.device, &counts, nullptr); result < 0) {
        return std::format("the driver gave no fault record ({})", static_cast<int>(result));
    }
    counts.addressInfoCount = std::min(counts.addressInfoCount, kMostEntries);
    counts.vendorInfoCount = std::min(counts.vendorInfoCount, kMostEntries);
    // (0 unless the device was made to keep it)
    counts.vendorBinarySize = g_card.ask.deviceFaultVendorBinary == VK_TRUE ? std::min<VkDeviceSize>(counts.vendorBinarySize, kMostBinary) : 0;
    fault->binary.resize(static_cast<std::size_t>(counts.vendorBinarySize));
    std::vector<VkDeviceFaultAddressInfoEXT> addresses(counts.addressInfoCount);
    std::vector<VkDeviceFaultVendorInfoEXT>  vendor(counts.vendorInfoCount);
    VkDeviceFaultInfoEXT                     info = {};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT;
    info.pAddressInfos = addresses.empty() ? nullptr : addresses.data();
    info.pVendorInfos = vendor.empty() ? nullptr : vendor.data();
    info.pVendorBinaryData = fault->binary.empty() ? nullptr : fault->binary.data();
    if (const VkResult result = ask(g.device, &counts, &info); result < 0) { // (VK_INCOMPLETE is above 0: the lists were cut)
        fault->binary.clear();
        return std::format("the driver gave no fault record ({})", static_cast<int>(result));
    }
    fault->binary.resize(std::min(fault->binary.size(), static_cast<std::size_t>(counts.vendorBinarySize))); // (as much as it wrote)
    fault->words = info.description;
    for (std::uint32_t i = 0; i < counts.addressInfoCount; ++i) {
        fault->addresses.push_back({static_cast<int>(addresses[i].addressType), addresses[i].reportedAddress, addresses[i].addressPrecision});
    }
    for (std::uint32_t i = 0; i < counts.vendorInfoCount; ++i) {
        fault->vendor.push_back({vendor[i].description, vendor[i].vendorFaultCode, vendor[i].vendorFaultData});
    }
    return {};
}

// Where a frame's own data lies: in the card's memory the game writes straight into, or in the PC's.
std::string MemoryWords() {
    constexpr VkMemoryPropertyFlags kWritten = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    const auto                     &memory = g.memory_properties;
    VkDeviceSize                    card = 0, written = 0;
    for (std::uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
        const VkDeviceSize size = memory.memoryHeaps[memory.memoryTypes[i].heapIndex].size;
        const auto         flags = memory.memoryTypes[i].propertyFlags;
        card = flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT ? std::max(card, size) : card;
        written = (flags & kWritten) == kWritten ? std::max(written, size) : written;
    }
    std::size_t chunks = 0, on_card = 0;
    for (const auto &frame : g.frames) {
        chunks += frame.chunks.size();
        on_card += static_cast<std::size_t>(std::ranges::count_if(frame.chunks, [](const auto &chunk) { return chunk.device_local; }));
    }
    const char *set = std::getenv("KZ_TRANSIENT_MEMORY");
    return std::format("frame memory: {} of {} blocks on the card (writes reach {} of its {} MiB; KZ_TRANSIENT_MEMORY={})", on_card,
                       chunks, written >> 20, card >> 20, set != nullptr ? set : "unset");
}

// The driver's binary record, beside the crash report: the port writes report.txt into this run's folder of crashes\ after these
// words (port crash_report.cpp), and takes the folder as it finds it. What was written, or that it was not.
std::string KeepBinary(const std::vector<std::uint8_t> &binary) {
    const std::filesystem::path folder = PathsSaveRoot() / "crashes" / LogSessionId();
    std::error_code             error;
    std::filesystem::create_directories(folder, error);
    std::ofstream file(folder / kBinaryName, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char *>(binary.data()), static_cast<std::streamsize>(binary.size()));
    file.close();
    return file ? std::format("{}, {} bytes", kBinaryName, binary.size()) : std::format("{} could not be written", kBinaryName);
}

std::string LostWords() {
    CardFault         fault = g_card.fault;
    const std::string none = g_card.made ? std::string() : AskDriver(&fault);
    std::string       out = g_card.made ? "driver (a test's made record): " : "driver: ";
    out += !none.empty() ? none : fault.words.empty() ? "a record with no words" : fault.words;
    for (const CardFault::Address &one : fault.addresses) {
        out += std::format("\n  {} {:#x} (within {:#x})", KindWords(one.kind), one.at, one.within);
    }
    if (!fault.binary.empty()) {
        out += "\nbinary: " + KeepBinary(fault.binary);
    }
    out += "\ncard: " + g_card.name + "\n" + MemoryWords();
    out += std::format("\nnow: frame {} {}, slot {}, {} meshes, {} flat draws", g.frame_serial, g.in_frame ? "open" : "closed",
                       g.frame_slot, g.counters.mesh_draws, g.counters.draws_2d);
    for (const CardFault::Vendor &one : fault.vendor) {
        out += std::format("\n  vendor: {} (code {:#x}, data {:#x})", one.words, one.code, one.data);
    }
    for (std::size_t slot = 0; slot < g_card.sent.size(); ++slot) {
        if (const SentFrame &one = g_card.sent[slot]; one.serial != 0) {
            out += std::format("\n  slot {}: frame {} list {} {}, {} meshes, {} flat, {} passes, {} bytes{}", slot, one.serial, one.list,
                               one.between ? "in-between" : "whole", one.meshes, one.flat, one.passes, one.bytes,
                               g.frames[slot].pending ? ", not seen finished" : "");
        }
    }
    return out;
}

} // namespace

void coop::lobby::CardFaultMade(const CardFault &fault) {
    g_card.made = true;
    g_card.fault = fault;
}

void coop::lobby::CardRefuseNext() {
    g_refuse_next = true;
}

void CoopSeamCardDevice(VkDeviceCreateInfo *info) {
    VkPhysicalDeviceDriverProperties driver = {};
    driver.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
    VkPhysicalDeviceProperties2 properties = {};
    properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    properties.pNext = &driver;
    vkGetPhysicalDeviceProperties2(g.physical_device, &properties);
    g_card.name = std::format("{}, {} {} ({:#x})", g.properties.deviceName, driver.driverName, driver.driverInfo, g.properties.driverVersion);

    g_card.ask = {};
    g_card.ask.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT;
    if (Offers(VK_EXT_DEVICE_FAULT_EXTENSION_NAME)) {
        VkPhysicalDeviceFeatures2 has = {};
        has.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        has.pNext = &g_card.ask;
        vkGetPhysicalDeviceFeatures2(g.physical_device, &has);
    }
    g_card.offered = g_card.ask.deviceFault == VK_TRUE;
    g_card.refused = false;
    g_card.making = nullptr;
    const bool refuse = std::exchange(g_refuse_next, false);
    if (!g_card.offered && !refuse) {
        return;
    }
    g_card.making = info;
    g_card.features = info->pNext;
    g_card.extensions.assign(info->ppEnabledExtensionNames, info->ppEnabledExtensionNames + info->enabledExtensionCount);
    g_card.extensions.push_back(refuse ? "VK_COOP_row_refused" : VK_EXT_DEVICE_FAULT_EXTENSION_NAME);
    if (g_card.offered) {
        g_card.ask.pNext = const_cast<void *>(info->pNext);
        info->pNext = &g_card.ask;
    }
    info->ppEnabledExtensionNames = g_card.extensions.data();
    info->enabledExtensionCount = static_cast<std::uint32_t>(g_card.extensions.size());
}

void CoopSeamCardMade() {
    g_card.making = nullptr;
    coop::LogLine("card: %s; fault record if it stops: %s", g_card.name.c_str(),
                  g_card.refused   ? "no, the device refused it"
                  : g_card.offered ? "yes"
                                   : "not offered");
}

void CoopSeamCardFrame(int between) {
    coop::stands::CardMark("a picture given to the card");
    g_card.sent[g.frame_slot] = {g.frame_serial,       g.list_serial,     g.counters.transient_bytes, g.counters.mesh_draws,
                                 g.counters.draws_2d, g.counters.passes, between != 0};
}

int CoopSeamCardFailed(int result, const char *call) {
    if (VkDeviceCreateInfo *info = std::exchange(g_card.making, nullptr); info != nullptr) {
        // Only the device's making lies between CoopSeamCardDevice and CoopSeamCardMade: as Kazarov asked for it, then.
        info->pNext = g_card.features;
        info->enabledExtensionCount -= 1; // ours is the last
        g_card.refused = true;
        coop::LogLine("card: the device was refused with the fault record (%d): made without it", result);
        gfx::detail::Check(vkCreateDevice(g.physical_device, info, nullptr, &g.device), call); // (refused again: the game's own failure)
        return 1;
    }
    if (result == VK_ERROR_DEVICE_LOST && !coop::SwitchOn(coop::TestSwitch::kCardLostPlain)) {
        gfx::detail::Fatal("%s failed (%d): the graphics card stopped\n%s", call, result, LostWords().c_str());
    }
    return 0;
}
