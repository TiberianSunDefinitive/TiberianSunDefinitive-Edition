add_executable(SurvivorSeats
    "${CMAKE_CURRENT_SOURCE_DIR}/survivorseatstest.cpp"
)

target_compile_features(SurvivorSeats PRIVATE cxx_std_20)

target_include_directories(SurvivorSeats PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SurvivorSeats PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME survivorseats COMMAND SurvivorSeats)
