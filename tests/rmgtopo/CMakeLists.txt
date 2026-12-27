add_executable(RmgTopo
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgtopo_test.cpp"
)

target_compile_features(RmgTopo PRIVATE cxx_std_20)

target_include_directories(RmgTopo PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgTopo PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgtopo COMMAND RmgTopo)
