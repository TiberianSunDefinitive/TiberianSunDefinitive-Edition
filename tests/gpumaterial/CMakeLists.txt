# Compiled straight into the harness along with gamedirs and dbgprint (see tests/gamedirs)
# so tests stay outside code/ and exercise -DATADIR fallback cleanly.
add_executable(GpuMaterialTest
    "${CMAKE_CURRENT_SOURCE_DIR}/gpumaterialtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/gpumaterial.cpp"
    "${CMAKE_SOURCE_DIR}/code/gamedirs.cpp"
    "${CMAKE_SOURCE_DIR}/code/profile.cpp"
    "${CMAKE_SOURCE_DIR}/code/cdfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/bfiofile.cpp"
    "${CMAKE_SOURCE_DIR}/code/rawfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/fileerrorlog.cpp"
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
    "${CMAKE_SOURCE_DIR}/code/straw.cpp"
    "${CMAKE_SOURCE_DIR}/code/trim.cpp"
    "${CMAKE_SOURCE_DIR}/code/xpipe.cpp"
    "${CMAKE_SOURCE_DIR}/code/xstraw.cpp"
)

target_compile_features(GpuMaterialTest PRIVATE cxx_std_20)

target_include_directories(GpuMaterialTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${OPENTS_GENERATED_DIR}"
)

add_dependencies(GpuMaterialTest OpenTSBuildStamp)

target_compile_definitions(GpuMaterialTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(GpuMaterialTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(GpuMaterialTest PRIVATE kernel32 user32 shell32)

set_target_properties(GpuMaterialTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gpumaterial COMMAND GpuMaterialTest)
