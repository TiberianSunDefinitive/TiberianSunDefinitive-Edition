add_executable(EvenWayTest
    "${CMAKE_CURRENT_SOURCE_DIR}/evenwaytest.cpp"
)

target_compile_features(EvenWayTest PRIVATE cxx_std_20)

target_include_directories(EvenWayTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(EvenWayTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME evenway COMMAND EvenWayTest)
