add_executable(FlightDynamicsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/flightdynamicstest.cpp"
)

target_compile_features(FlightDynamicsTest PRIVATE cxx_std_20)

target_include_directories(FlightDynamicsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(FlightDynamicsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME flightdynamics COMMAND FlightDynamicsTest)
