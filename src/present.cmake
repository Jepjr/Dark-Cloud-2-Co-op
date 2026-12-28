# present.cmake: the system libraries present\pad_speaker.hpp asks which controller a sound device is built into (Windows' device list and its
# sound devices). On ct_options as transport.cmake's are.
if(WIN32)
    target_link_libraries(ct_options INTERFACE cfgmgr32 ole32)
endif()
