add_executable(LoadScreenTest
    "${CMAKE_CURRENT_SOURCE_DIR}/loadscreentest.cpp"
)

target_compile_features(LoadScreenTest PRIVATE cxx_std_20)

target_include_directories(LoadScreenTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(LoadScreenTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(LoadScreenTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME loadscreen COMMAND LoadScreenTest)
