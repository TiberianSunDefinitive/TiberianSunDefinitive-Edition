add_executable(AnimStyleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/animstyletest.cpp"
)

target_compile_features(AnimStyleTest PRIVATE cxx_std_20)

target_include_directories(AnimStyleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(AnimStyleTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(AnimStyleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME animstyle COMMAND AnimStyleTest)
