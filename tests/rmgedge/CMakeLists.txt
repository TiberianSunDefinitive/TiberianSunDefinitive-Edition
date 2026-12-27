add_executable(RMGEdgeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgedgetest.cpp"
)

target_compile_features(RMGEdgeTest PRIVATE cxx_std_20)

target_include_directories(RMGEdgeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGEdgeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgedge COMMAND RMGEdgeTest)
