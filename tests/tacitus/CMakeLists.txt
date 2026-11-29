add_executable(TacitusTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tacitustest.cpp"
)

target_compile_features(TacitusTest PRIVATE cxx_std_20)

target_include_directories(TacitusTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TacitusTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tacitus COMMAND TacitusTest)
