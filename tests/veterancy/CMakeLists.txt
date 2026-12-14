add_executable(VeterancyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/veterancytest.cpp"
)

target_compile_features(VeterancyTest PRIVATE cxx_std_20)

target_include_directories(VeterancyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VeterancyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME veterancy COMMAND VeterancyTest)
