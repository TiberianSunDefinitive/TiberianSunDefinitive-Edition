add_executable(WaterGlintTest
    "${CMAKE_CURRENT_SOURCE_DIR}/waterglinttest.cpp"
)

target_compile_features(WaterGlintTest PRIVATE cxx_std_20)

target_include_directories(WaterGlintTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WaterGlintTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME waterglint COMMAND WaterGlintTest)
