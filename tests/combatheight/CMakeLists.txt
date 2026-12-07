add_executable(CombatHeightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/combatheighttest.cpp"
)

target_compile_features(CombatHeightTest PRIVATE cxx_std_20)

target_include_directories(CombatHeightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CombatHeightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME combatheight COMMAND CombatHeightTest)
