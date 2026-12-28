# utf8.cmake: core/utf8.rc (the programs' code page is UTF-8) linked into each of our programs that opens a path. Included at the
# end of port\CMakeLists.txt after data.cmake (dc2data) and luau.cmake (luau-precompile), whose targets it names.
if(WIN32)
    foreach(target IN ITEMS darkchronicle dc2data luau-precompile)
        if(TARGET ${target})
            target_sources(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/coop/core/utf8.rc)
        endif()
    endforeach()
endif()
