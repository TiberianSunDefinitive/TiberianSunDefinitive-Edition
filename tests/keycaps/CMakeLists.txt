add_executable(KeyCapsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/keycapstest.cpp"
)

target_compile_features(KeyCapsTest PRIVATE cxx_std_20)

target_include_directories(KeyCapsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(KeyCapsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME keycaps COMMAND KeyCapsTest)
