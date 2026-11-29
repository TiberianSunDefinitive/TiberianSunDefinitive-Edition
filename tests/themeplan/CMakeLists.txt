add_executable(ThemePlan
    "${CMAKE_CURRENT_SOURCE_DIR}/themeplantest.cpp"
)

target_compile_features(ThemePlan PRIVATE cxx_std_20)

target_include_directories(ThemePlan PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ThemePlan PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME themeplan COMMAND ThemePlan)
