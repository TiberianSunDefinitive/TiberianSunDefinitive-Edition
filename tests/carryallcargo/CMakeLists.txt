add_executable(CarryallCargoTest
    "${CMAKE_CURRENT_SOURCE_DIR}/carryallcargotest.cpp"
)

target_compile_features(CarryallCargoTest PRIVATE cxx_std_20)

target_include_directories(CarryallCargoTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CarryallCargoTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME carryallcargo COMMAND CarryallCargoTest)
