add_executable(RMGStepsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgstepstest.cpp"
)

target_compile_features(RMGStepsTest PRIVATE cxx_std_20)

target_include_directories(RMGStepsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGStepsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgsteps COMMAND RMGStepsTest)
