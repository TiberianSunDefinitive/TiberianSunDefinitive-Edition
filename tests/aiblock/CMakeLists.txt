add_executable(AIBlockTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aiblocktest.cpp"
)

target_compile_features(AIBlockTest PRIVATE cxx_std_20)

target_include_directories(AIBlockTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AIBlockTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aiblock COMMAND AIBlockTest)
