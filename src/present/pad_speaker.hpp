// pad_speaker.hpp: which controller a sound device is built into, as Windows knows it: every part of one device in a player's hands (its buttons, its
// speaker) has the same container id. Jep, 2026-12-28. A controller's sound device names no controller, and SDL gives neither id. Reads the
// system's list of devices alone: no device is opened. A header alone, for split_view.cpp.
#pragma once

#include <windows.h>
// (after windows.h)
#include <cfgmgr32.h>
#include <mmdeviceapi.h>
#include <objbase.h>
#include <propsys.h>

#include <string>
#include <vector>

#include "coop/split/sound_device.hpp"

namespace coop {

inline std::wstring WideOf(const std::string &text) {
    std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), static_cast<int>(wide.size()));
    return wide.c_str();
}

inline std::string NarrowOf(const wchar_t *text) {
    std::string narrow(static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, narrow.data(), static_cast<int>(narrow.size()), nullptr, nullptr);
    return narrow.c_str();
}

// "": none. Windows gives what is part of the PC itself one id for all of it: that says nothing, and is none.
inline std::string ContainerText(const GUID &id) {
    static constexpr GUID kThisPc = {0x00000000, 0x0000, 0x0000, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}}; // CONST
    wchar_t text[40] = L"";
    return IsEqualGUID(id, GUID{}) || IsEqualGUID(id, kThisPc) || StringFromGUID2(id, text, 40) == 0 ? "" : NarrowOf(text);
}

// The container of a controller by its path (SDL_GetGamepadPathForID: the device interface's own name), "" when Windows knows none.
inline std::string PadContainer(const std::string &path) {
    static constexpr DEVPROPKEY kInstance = {{0x78c34fc8, 0x104a, 0x4aca, {0x9e, 0xa4, 0x52, 0x4d, 0x52, 0x99, 0x6e, 0x57}}, 256}; // CONST. DEVPKEY_Device_InstanceId
    static constexpr DEVPROPKEY kContainer = {{0x8c7ed206, 0x3f8a, 0x4827, {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}}, 2}; // CONST. DEVPKEY_Device_ContainerId
    wchar_t     instance[MAX_DEVICE_ID_LEN + 1] = L"";
    ULONG       size = sizeof instance - sizeof(wchar_t);
    DEVPROPTYPE type = 0;
    DEVINST     node = 0;
    GUID        id{};
    if (path.empty() || CM_Get_Device_Interface_PropertyW(WideOf(path).c_str(), &kInstance, &type, reinterpret_cast<PBYTE>(instance), &size, 0) != CR_SUCCESS ||
        CM_Locate_DevNodeW(&node, instance, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) {
        return "";
    }
    size = sizeof id;
    return CM_Get_DevNode_PropertyW(node, &kContainer, &type, reinterpret_cast<PBYTE>(&id), &size, 0) == CR_SUCCESS ? ContainerText(id) : "";
}

// Every sound device that plays, by the name SDL has it by, and its container.
inline std::vector<split::SpeakerThere> SpeakersThere() {
    static constexpr PROPERTYKEY kName = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14}; // CONST. PKEY_Device_FriendlyName
    static constexpr PROPERTYKEY kContainer = {{0x8c7ed206, 0x3f8a, 0x4827, {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}}, 2}; // CONST. PKEY_Device_ContainerId
    static constexpr GUID kEnumerator = {0xbcde0395, 0xe52f, 0x467c, {0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e}}; // CONST. CLSID_MMDeviceEnumerator
    static constexpr GUID kEnumeratorFace = {0xa95664d2, 0x9614, 0x4f35, {0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6}}; // CONST. IID_IMMDeviceEnumerator
    std::vector<split::SpeakerThere> there;
    const HRESULT                    com = CoInitializeEx(nullptr, COINIT_MULTITHREADED); // (refused where the thread has the other kind: as good)
    IMMDeviceEnumerator             *all = nullptr;
    IMMDeviceCollection             *list = nullptr;
    UINT                             count = 0;
    if (SUCCEEDED(CoCreateInstance(kEnumerator, nullptr, CLSCTX_ALL, kEnumeratorFace, reinterpret_cast<void **>(&all))) &&
        SUCCEEDED(all->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &list))) {
        list->GetCount(&count);
    }
    for (UINT i = 0; i < count; i++) {
        IMMDevice      *device = nullptr;
        IPropertyStore *store = nullptr;
        if (SUCCEEDED(list->Item(i, &device)) && SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store))) {
            PROPVARIANT name, id;
            PropVariantInit(&name);
            PropVariantInit(&id);
            if (SUCCEEDED(store->GetValue(kName, &name)) && name.vt == VT_LPWSTR) {
                const bool known = SUCCEEDED(store->GetValue(kContainer, &id)) && id.vt == VT_CLSID;
                there.push_back({NarrowOf(name.pwszVal), known ? ContainerText(*id.puuid) : ""});
            }
            PropVariantClear(&name);
            PropVariantClear(&id);
        }
        if (store != nullptr) {
            store->Release();
        }
        if (device != nullptr) {
            device->Release();
        }
    }
    if (list != nullptr) {
        list->Release();
    }
    if (all != nullptr) {
        all->Release();
    }
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return there;
}

} // namespace coop
