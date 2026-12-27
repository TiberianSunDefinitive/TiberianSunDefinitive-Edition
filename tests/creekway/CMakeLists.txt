add_executable(CreekWayTest
    "${CMAKE_CURRENT_SOURCE_DIR}/creekwaytest.cpp"
)

target_compile_features(CreekWayTest PRIVATE cxx_std_20)

target_include_directories(CreekWayTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CreekWayTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME creekway COMMAND CreekWayTest)
