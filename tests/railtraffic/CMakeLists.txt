add_executable(RailTrafficTest
    "${CMAKE_CURRENT_SOURCE_DIR}/railtraffic_test.cpp"
)

target_compile_features(RailTrafficTest PRIVATE cxx_std_20)

target_include_directories(RailTrafficTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RailTrafficTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME railtraffic COMMAND RailTrafficTest)
