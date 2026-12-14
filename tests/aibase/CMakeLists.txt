add_executable(AIBaseTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aibasetest.cpp"
)

target_compile_features(AIBaseTest PRIVATE cxx_std_20)

target_include_directories(AIBaseTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AIBaseTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aibase COMMAND AIBaseTest)
