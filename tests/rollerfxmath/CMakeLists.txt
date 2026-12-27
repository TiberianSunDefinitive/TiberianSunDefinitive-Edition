add_executable(RollerFXMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rollerfxmathtest.cpp"
)

target_compile_features(RollerFXMathTest PRIVATE cxx_std_20)

target_include_directories(RollerFXMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RollerFXMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rollerfxmath COMMAND RollerFXMathTest)
