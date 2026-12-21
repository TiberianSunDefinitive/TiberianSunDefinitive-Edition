add_executable(SideArchivesTest
    "${CMAKE_CURRENT_SOURCE_DIR}/sidearchivestest.cpp"
    "${CMAKE_SOURCE_DIR}/code/mixfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/ccfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/cdfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/bfiofile.cpp"
    "${CMAKE_SOURCE_DIR}/code/rawfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/fileerrorlog.cpp"
    "${CMAKE_SOURCE_DIR}/code/blowfish.cpp"
    "${CMAKE_SOURCE_DIR}/code/blwstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/iblowfish_i.c"
    "${CMAKE_SOURCE_DIR}/code/pk.cpp"
    "${CMAKE_SOURCE_DIR}/code/pkstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/rndstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/sha.cpp"
    "${CMAKE_SOURCE_DIR}/code/shastraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/xstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/straw.cpp"
    "${CMAKE_SOURCE_DIR}/code/crc.cpp"
    "${CMAKE_SOURCE_DIR}/code/buff.cpp"
    "${CMAKE_SOURCE_DIR}/code/int.cpp"
    "${CMAKE_SOURCE_DIR}/code/mpmath.cpp"
    "${CMAKE_SOURCE_DIR}/code/dbgprint.cpp"
)

target_compile_features(SideArchivesTest PRIVATE cxx_std_20)

target_include_directories(SideArchivesTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${OPENTS_GENERATED_DIR}"
)

add_dependencies(SideArchivesTest OpenTSBuildStamp)

target_compile_definitions(SideArchivesTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(SideArchivesTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(SideArchivesTest PRIVATE kernel32 user32 shell32)

set_target_properties(SideArchivesTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME sidearchives COMMAND SideArchivesTest)
