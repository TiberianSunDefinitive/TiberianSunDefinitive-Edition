add_executable(RmgHoles
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgholestest.cpp"
)

target_compile_features(RmgHoles PRIVATE cxx_std_20)

target_include_directories(RmgHoles PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgHoles PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgholes COMMAND RmgHoles)
