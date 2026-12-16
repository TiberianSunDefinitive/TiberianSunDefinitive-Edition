add_executable(PassengerSizeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/passengersizetest.cpp"
)

target_compile_features(PassengerSizeTest PRIVATE cxx_std_20)

target_include_directories(PassengerSizeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PassengerSizeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME passengersize COMMAND PassengerSizeTest)
