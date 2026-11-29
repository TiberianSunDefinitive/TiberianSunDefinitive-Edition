add_executable(BuildOrderTest
    "${CMAKE_CURRENT_SOURCE_DIR}/buildordertest.cpp"
)

target_compile_features(BuildOrderTest PRIVATE cxx_std_20)

target_include_directories(BuildOrderTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BuildOrderTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME buildorder COMMAND BuildOrderTest)
