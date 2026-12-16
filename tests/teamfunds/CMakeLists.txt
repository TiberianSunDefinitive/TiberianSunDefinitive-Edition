add_executable(TeamFundsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/teamfundstest.cpp"
)

target_compile_features(TeamFundsTest PRIVATE cxx_std_20)

target_include_directories(TeamFundsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TeamFundsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME teamfunds COMMAND TeamFundsTest)
