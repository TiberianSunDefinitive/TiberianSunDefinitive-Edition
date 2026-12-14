add_executable(CnCNetPacingTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cncnetpacingtest.cpp"
)

target_compile_features(CnCNetPacingTest PRIVATE cxx_std_20)

target_include_directories(CnCNetPacingTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CnCNetPacingTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cncnetpacing COMMAND CnCNetPacingTest)
