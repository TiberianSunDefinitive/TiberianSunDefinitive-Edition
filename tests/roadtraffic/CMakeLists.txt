add_executable(RoadTrafficTest
    "${CMAKE_CURRENT_SOURCE_DIR}/roadtraffictest.cpp"
)

target_compile_features(RoadTrafficTest PRIVATE cxx_std_20)

target_include_directories(RoadTrafficTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RoadTrafficTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME roadtraffic COMMAND RoadTrafficTest)
