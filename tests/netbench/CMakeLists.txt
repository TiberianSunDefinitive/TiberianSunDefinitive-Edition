add_executable(NetBenchTest
    "${CMAKE_CURRENT_SOURCE_DIR}/netbenchtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/netbench.cpp"
    "${CMAKE_SOURCE_DIR}/code/devsuite.cpp"
    "${CMAKE_SOURCE_DIR}/code/_event.cpp"
    "${CMAKE_SOURCE_DIR}/code/mpload.cpp"
    "${CMAKE_SOURCE_DIR}/code/netadmit.cpp"
    "${CMAKE_SOURCE_DIR}/code/netglobal.cpp"
    "${CMAKE_SOURCE_DIR}/code/netpacket.cpp"
    "${CMAKE_SOURCE_DIR}/code/netreader.cpp"
    "${CMAKE_SOURCE_DIR}/code/netsemantic.cpp"
    "${CMAKE_SOURCE_DIR}/code/desync.cpp"
    "${CMAKE_SOURCE_DIR}/code/dbgprint.cpp"
)

target_compile_features(NetBenchTest PRIVATE cxx_std_20)

target_include_directories(NetBenchTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${OPENTS_GENERATED_DIR}"
)

add_dependencies(NetBenchTest OpenTSBuildStamp)

target_compile_definitions(NetBenchTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(NetBenchTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(NetBenchTest PRIVATE kernel32 user32 shell32)

set_target_properties(NetBenchTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME netbench COMMAND NetBenchTest)
