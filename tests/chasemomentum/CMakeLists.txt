add_executable(ChaseMomentumTest
    "${CMAKE_CURRENT_SOURCE_DIR}/chasemomentumtest.cpp"
)

target_compile_features(ChaseMomentumTest PRIVATE cxx_std_20)

target_include_directories(ChaseMomentumTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ChaseMomentumTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME chasemomentum COMMAND ChaseMomentumTest)
