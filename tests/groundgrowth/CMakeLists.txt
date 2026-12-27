add_executable(GroundGrowthTest
    "${CMAKE_CURRENT_SOURCE_DIR}/groundgrowth_test.cpp"
)

target_compile_features(GroundGrowthTest PRIVATE cxx_std_20)

target_include_directories(GroundGrowthTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GroundGrowthTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME groundgrowth COMMAND GroundGrowthTest)
