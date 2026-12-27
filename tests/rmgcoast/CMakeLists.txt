add_executable(RMGCoastTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgcoasttest.cpp"
)

target_compile_features(RMGCoastTest PRIVATE cxx_std_20)

target_include_directories(RMGCoastTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGCoastTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgcoast COMMAND RMGCoastTest)
