add_executable(ClockFace
    "${CMAKE_CURRENT_SOURCE_DIR}/clockfacetest.cpp"
)

target_compile_features(ClockFace PRIVATE cxx_std_20)

target_include_directories(ClockFace PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ClockFace PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME clockface COMMAND ClockFace)
