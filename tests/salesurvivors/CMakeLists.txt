add_executable(SaleSurvivorsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/salesurvivorstest.cpp"
)

target_compile_features(SaleSurvivorsTest PRIVATE cxx_std_20)

target_include_directories(SaleSurvivorsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(SaleSurvivorsTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(SaleSurvivorsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME salesurvivors COMMAND SaleSurvivorsTest)
