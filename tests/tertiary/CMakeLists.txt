add_executable(TertiaryWeapon
    "${CMAKE_CURRENT_SOURCE_DIR}/tertiarytest.cpp"
)

target_compile_features(TertiaryWeapon PRIVATE cxx_std_20)

target_include_directories(TertiaryWeapon PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TertiaryWeapon PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tertiary COMMAND TertiaryWeapon)
