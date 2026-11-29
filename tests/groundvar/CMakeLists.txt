add_executable(GroundVarTest
    "${CMAKE_CURRENT_SOURCE_DIR}/groundvar_test.cpp"
)

target_compile_features(GroundVarTest PRIVATE cxx_std_20)

target_include_directories(GroundVarTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GroundVarTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME groundvar COMMAND GroundVarTest)
