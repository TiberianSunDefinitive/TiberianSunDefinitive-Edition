add_executable(AIStylesTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aistylestest.cpp"
)

target_compile_features(AIStylesTest PRIVATE cxx_std_20)

target_include_directories(AIStylesTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AIStylesTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aistyles COMMAND AIStylesTest)
