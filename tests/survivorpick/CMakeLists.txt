add_executable(SurvivorPickTest
    "${CMAKE_CURRENT_SOURCE_DIR}/survivorpicktest.cpp"
)

target_compile_features(SurvivorPickTest PRIVATE cxx_std_20)

target_include_directories(SurvivorPickTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SurvivorPickTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME survivorpick COMMAND SurvivorPickTest)
