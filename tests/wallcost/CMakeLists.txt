add_executable(WallCostTest
    "${CMAKE_CURRENT_SOURCE_DIR}/wallcosttest.cpp"
)

target_compile_features(WallCostTest PRIVATE cxx_std_20)

target_include_directories(WallCostTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WallCostTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME wallcost COMMAND WallCostTest)
