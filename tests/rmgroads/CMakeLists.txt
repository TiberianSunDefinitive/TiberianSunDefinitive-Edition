add_executable(RMGRoadsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgroadstest.cpp"
)

target_compile_features(RMGRoadsTest PRIVATE cxx_std_20)

target_include_directories(RMGRoadsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGRoadsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgroads COMMAND RMGRoadsTest)
