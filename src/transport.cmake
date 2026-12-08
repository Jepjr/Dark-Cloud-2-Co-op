# transport.cmake: the system libraries for the co-op layer's transport (src/transport/socket.cpp and upnp.cpp declare the
# Winsock calls they use by hand, steam_check.cpp the registry read; none names a system header). On ct_options, as
# movies.cmake links its library: every target that takes the port's objects (the game, its tests) links through it.
if(WIN32)
    target_link_libraries(ct_options INTERFACE ws2_32 advapi32)
endif()
