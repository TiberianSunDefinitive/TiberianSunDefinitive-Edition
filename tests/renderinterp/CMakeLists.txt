add_executable(RenderInterpTest
    "${CMAKE_CURRENT_SOURCE_DIR}/renderinterptest.cpp"
)

target_compile_features(RenderInterpTest PRIVATE cxx_std_20)

target_include_directories(RenderInterpTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RenderInterpTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME renderinterp COMMAND RenderInterpTest)
