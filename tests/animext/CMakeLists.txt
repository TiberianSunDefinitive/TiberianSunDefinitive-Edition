add_executable(AnimExtTest
    "${CMAKE_CURRENT_SOURCE_DIR}/animexttest.cpp"
)

target_compile_features(AnimExtTest PRIVATE cxx_std_20)

target_include_directories(AnimExtTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AnimExtTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME animext COMMAND AnimExtTest)
