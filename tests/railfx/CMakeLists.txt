add_executable(RailFXTest
    "${CMAKE_CURRENT_SOURCE_DIR}/railfx_test.cpp"
)

target_compile_features(RailFXTest PRIVATE cxx_std_20)

target_include_directories(RailFXTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RailFXTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME railfx COMMAND RailFXTest)
