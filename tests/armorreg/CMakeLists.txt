add_executable(ArmorRegTest
    "${CMAKE_CURRENT_SOURCE_DIR}/armorregtest.cpp"
)

target_compile_features(ArmorRegTest PRIVATE cxx_std_20)

target_include_directories(ArmorRegTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ArmorRegTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME armorreg COMMAND ArmorRegTest)
