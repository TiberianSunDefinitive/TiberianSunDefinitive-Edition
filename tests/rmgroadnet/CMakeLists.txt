add_executable(RMGRoadNetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgroadnet_test.cpp"
)

target_compile_features(RMGRoadNetTest PRIVATE cxx_std_20)

target_include_directories(RMGRoadNetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGRoadNetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgroadnet COMMAND RMGRoadNetTest)
