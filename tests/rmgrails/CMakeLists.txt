add_executable(RMGRailsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgrails_test.cpp"
)

target_compile_features(RMGRailsTest PRIVATE cxx_std_20)

target_include_directories(RMGRailsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGRailsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgrails COMMAND RMGRailsTest)
