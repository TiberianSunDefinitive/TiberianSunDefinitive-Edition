
add_executable(RmgSpeed
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgspeedtest.cpp"
)

target_compile_features(RmgSpeed PRIVATE cxx_std_20)

target_include_directories(RmgSpeed PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgSpeed PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgspeed COMMAND RmgSpeed)
