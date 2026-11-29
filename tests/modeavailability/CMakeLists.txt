add_executable(ModeAvailabilityTest
    "${CMAKE_CURRENT_SOURCE_DIR}/modeavailabilitytest.cpp"
)

target_compile_features(ModeAvailabilityTest PRIVATE cxx_std_20)

target_include_directories(ModeAvailabilityTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ModeAvailabilityTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME modeavailability COMMAND ModeAvailabilityTest)
