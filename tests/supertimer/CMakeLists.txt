add_executable(SuperTimerTest
    "${CMAKE_CURRENT_SOURCE_DIR}/supertimertest.cpp"
)

target_compile_features(SuperTimerTest PRIVATE cxx_std_20)

target_include_directories(SuperTimerTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(SuperTimerTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(SuperTimerTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME supertimer COMMAND SuperTimerTest)
