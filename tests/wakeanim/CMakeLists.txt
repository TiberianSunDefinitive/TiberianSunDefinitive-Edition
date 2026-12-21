add_executable(WakeAnimTest
    "${CMAKE_CURRENT_SOURCE_DIR}/wakeanimtest.cpp"
)

target_compile_features(WakeAnimTest PRIVATE cxx_std_20)

target_include_directories(WakeAnimTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(WakeAnimTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(WakeAnimTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME wakeanim COMMAND WakeAnimTest)
