add_executable(DontScoreTallyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/dontscoretallytest.cpp"
)

target_compile_features(DontScoreTallyTest PRIVATE cxx_std_20)

target_include_directories(DontScoreTallyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DontScoreTallyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME dontscoretally COMMAND DontScoreTallyTest)
