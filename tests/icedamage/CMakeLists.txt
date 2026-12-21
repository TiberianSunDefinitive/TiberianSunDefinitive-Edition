add_executable(IceDamageTest
    "${CMAKE_CURRENT_SOURCE_DIR}/icedamagetest.cpp"
)

target_compile_features(IceDamageTest PRIVATE cxx_std_20)

target_include_directories(IceDamageTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(IceDamageTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME icedamage COMMAND IceDamageTest)
