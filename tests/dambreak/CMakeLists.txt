add_executable(DamBreakTest
    "${CMAKE_CURRENT_SOURCE_DIR}/dambreaktest.cpp"
)

target_compile_features(DamBreakTest PRIVATE cxx_std_20)

target_include_directories(DamBreakTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DamBreakTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME dambreak COMMAND DamBreakTest)
