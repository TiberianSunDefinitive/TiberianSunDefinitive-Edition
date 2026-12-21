add_executable(WarheadFXTest
    "${CMAKE_CURRENT_SOURCE_DIR}/warheadfxtest.cpp"
)

target_compile_features(WarheadFXTest PRIVATE cxx_std_20)

target_include_directories(WarheadFXTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(WarheadFXTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(WarheadFXTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME warheadfx COMMAND WarheadFXTest)
