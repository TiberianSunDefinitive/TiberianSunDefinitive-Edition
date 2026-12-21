add_executable(RocketLogicTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rocketlogictest.cpp"
)

target_compile_features(RocketLogicTest PRIVATE cxx_std_20)

target_include_directories(RocketLogicTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RocketLogicTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rocketlogic COMMAND RocketLogicTest)
