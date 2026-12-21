add_executable(StartPosPickTest
    "${CMAKE_CURRENT_SOURCE_DIR}/startpospicktest.cpp"
)

target_compile_features(StartPosPickTest PRIVATE cxx_std_20)

target_include_directories(StartPosPickTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(StartPosPickTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(StartPosPickTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME startpospick COMMAND StartPosPickTest)
