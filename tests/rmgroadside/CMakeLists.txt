add_executable(RMGRoadsideTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgroadsidetest.cpp"
)

target_compile_features(RMGRoadsideTest PRIVATE cxx_std_20)

target_include_directories(RMGRoadsideTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGRoadsideTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgroadside COMMAND RMGRoadsideTest)
