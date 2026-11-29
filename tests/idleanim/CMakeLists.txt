add_executable(IdleAnimTest
    "${CMAKE_CURRENT_SOURCE_DIR}/idleanimtest.cpp"
)

target_compile_features(IdleAnimTest PRIVATE cxx_std_20)

target_include_directories(IdleAnimTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(IdleAnimTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME idleanim COMMAND IdleAnimTest)
