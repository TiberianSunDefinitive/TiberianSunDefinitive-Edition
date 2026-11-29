add_executable(PronePickTest
    "${CMAKE_CURRENT_SOURCE_DIR}/pronepicktest.cpp"
)

target_compile_features(PronePickTest PRIVATE cxx_std_20)

target_include_directories(PronePickTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PronePickTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME pronepick COMMAND PronePickTest)
