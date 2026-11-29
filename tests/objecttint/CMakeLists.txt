add_executable(ObjectTintTest
    "${CMAKE_CURRENT_SOURCE_DIR}/objecttinttest.cpp"
)

target_compile_features(ObjectTintTest PRIVATE cxx_std_20)

target_include_directories(ObjectTintTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ObjectTintTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME objecttint COMMAND ObjectTintTest)
