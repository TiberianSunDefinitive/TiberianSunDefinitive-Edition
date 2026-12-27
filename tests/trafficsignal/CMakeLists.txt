add_executable(TrafficSignalTest
    "${CMAKE_CURRENT_SOURCE_DIR}/trafficsignaltest.cpp"
)

target_compile_features(TrafficSignalTest PRIVATE cxx_std_20)

target_include_directories(TrafficSignalTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TrafficSignalTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME trafficsignal COMMAND TrafficSignalTest)
