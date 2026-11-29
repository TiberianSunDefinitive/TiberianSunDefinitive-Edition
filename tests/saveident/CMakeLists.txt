add_executable(SaveIdentTest
    "${CMAKE_CURRENT_SOURCE_DIR}/saveidenttest.cpp"
)

target_compile_features(SaveIdentTest PRIVATE cxx_std_20)

target_include_directories(SaveIdentTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SaveIdentTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME saveident COMMAND SaveIdentTest)
target_compile_definitions(SaveIdentTest PRIVATE SAVESTAMPS_HEADER="${CMAKE_SOURCE_DIR}/code/savestamps.h")
