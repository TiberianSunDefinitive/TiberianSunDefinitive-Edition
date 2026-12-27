add_executable(LampDustTest
    "${CMAKE_CURRENT_SOURCE_DIR}/lampdusttest.cpp"
)

target_compile_features(LampDustTest PRIVATE cxx_std_20)

target_include_directories(LampDustTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LampDustTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lampdust COMMAND LampDustTest)
