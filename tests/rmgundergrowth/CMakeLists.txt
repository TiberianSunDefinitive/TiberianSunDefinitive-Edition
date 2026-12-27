add_executable(RMGUndergrowthTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgundergrowthtest.cpp"
)

target_compile_features(RMGUndergrowthTest PRIVATE cxx_std_20)

target_include_directories(RMGUndergrowthTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGUndergrowthTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgundergrowth COMMAND RMGUndergrowthTest)
