add_executable(StanceRules
    "${CMAKE_CURRENT_SOURCE_DIR}/stancetest.cpp"
)

target_compile_features(StanceRules PRIVATE cxx_std_20)

target_include_directories(StanceRules PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(StanceRules PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME stance COMMAND StanceRules)
