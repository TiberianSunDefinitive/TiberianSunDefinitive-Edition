add_executable(UnitIdleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/unitidletest.cpp"
)

target_compile_features(UnitIdleTest PRIVATE cxx_std_20)

target_include_directories(UnitIdleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(UnitIdleTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(UnitIdleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME unitidle COMMAND UnitIdleTest)
