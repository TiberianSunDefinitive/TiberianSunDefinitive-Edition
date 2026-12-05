# The campaign mission fixes' decisions are header-only and have no engine dependencies, so the
# harness compiles alone.
add_executable(MissionFixes
    "${CMAKE_CURRENT_SOURCE_DIR}/missionfixestest.cpp"
)

target_compile_features(MissionFixes PRIVATE cxx_std_20)

target_include_directories(MissionFixes PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MissionFixes PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME missionfixes COMMAND MissionFixes)
