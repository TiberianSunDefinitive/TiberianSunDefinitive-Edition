# WDT contract test harness
add_executable(WdtContract
    "${CMAKE_CURRENT_SOURCE_DIR}/wdtcontract.cpp"
    "${CMAKE_SOURCE_DIR}/code/mixfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/_mixfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/ccfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/cdfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/rawfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/fileerrorlog.cpp"
    "${CMAKE_SOURCE_DIR}/code/ramfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/bfiofile.cpp"
    "${CMAKE_SOURCE_DIR}/code/dbgprint.cpp"
    "${CMAKE_SOURCE_DIR}/code/ini.cpp"
    "${CMAKE_SOURCE_DIR}/code/b64pipe.cpp"
    "${CMAKE_SOURCE_DIR}/code/b64straw.cpp"
    "${CMAKE_SOURCE_DIR}/code/base64.cpp"
    "${CMAKE_SOURCE_DIR}/code/buff.cpp"
    "${CMAKE_SOURCE_DIR}/code/crc.cpp"
    "${CMAKE_SOURCE_DIR}/code/cstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/int.cpp"
    "${CMAKE_SOURCE_DIR}/code/mpmath.cpp"
    "${CMAKE_SOURCE_DIR}/code/pipe.cpp"
    "${CMAKE_SOURCE_DIR}/code/pk.cpp"
    "${CMAKE_SOURCE_DIR}/code/_pk.cpp"
    "${CMAKE_SOURCE_DIR}/code/pkstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/shastraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/straw.cpp"
    "${CMAKE_SOURCE_DIR}/code/rndstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/random.cpp"
    "${CMAKE_SOURCE_DIR}/code/syncrec.cpp"
    "${CMAKE_SOURCE_DIR}/code/_syncrec.cpp"
    "${CMAKE_SOURCE_DIR}/code/blowfish.cpp"
    "${CMAKE_SOURCE_DIR}/code/blwstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/sha.cpp"
    "${CMAKE_SOURCE_DIR}/code/trim.cpp"
    "${CMAKE_SOURCE_DIR}/code/xpipe.cpp"
    "${CMAKE_SOURCE_DIR}/code/xstraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/wdtstate.cpp"
    "${CMAKE_SOURCE_DIR}/code/wdthistory.cpp"
    "${CMAKE_SOURCE_DIR}/code/wdtcampaign.cpp"
    "${CMAKE_SOURCE_DIR}/code/wdtprops.cpp"
    "${CMAKE_SOURCE_DIR}/code/wdtgameoptions.cpp"
    "${CMAKE_SOURCE_DIR}/code/wdtconflict.cpp"
    "${CMAKE_SOURCE_DIR}/code/wdtnet.cpp"
    "${CMAKE_SOURCE_DIR}/code/packet.cpp"
    "${CMAKE_SOURCE_DIR}/code/field.cpp"
)

target_compile_features(WdtContract PRIVATE cxx_std_20)

target_include_directories(WdtContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${OPENTS_GENERATED_DIR}"
)

add_dependencies(WdtContract OpenTSBuildStamp)

target_compile_definitions(WdtContract PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX NO_BLOWFISH_DLL)

target_compile_options(WdtContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(WdtContract PRIVATE kernel32 user32 shell32 ws2_32)

set_target_properties(WdtContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME wdtcontract COMMAND WdtContract)
# Exit code 77 means the game data (WDT.MIX) is not installed, as in a fresh clone: skipped, not failed.
set_tests_properties(wdtcontract PROPERTIES SKIP_RETURN_CODE 77)
