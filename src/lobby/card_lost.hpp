// card_lost.hpp: what the graphics driver says when this copy's card stops (DCO2-NEW-coop-s8-card-hang). Jep, 2026-12-16.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace coop::lobby {

// The driver's record of the fault that lost the device (Vulkan's VK_EXT_device_fault), in plain values.
struct CardFault {
    struct Address {
        int           kind = 0; // VkDeviceFaultAddressTypeEXT
        std::uint64_t at = 0;
        std::uint64_t within = 0; // the address is known to this many bytes (a power of two)
    };
    struct Vendor {
        std::string   words;
        std::uint64_t code = 0, data = 0;
    };
    std::string               words;
    std::vector<Address>      addresses;
    std::vector<Vendor>       vendor;
    std::vector<std::uint8_t> binary; // the driver's own record, as it gave it (empty: none)
};

// A row's made record, told in place of the driver's: the driver may be asked only once a device is really lost. A test hook
// sets it just before it takes the lost-device path; the report names it as a test's.
void CardFaultMade(const CardFault &fault);

// A row's: the next device is asked for with an extension no card has, so the driver itself refuses it, once. Before main.
void CardRefuseNext();

} // namespace coop::lobby
