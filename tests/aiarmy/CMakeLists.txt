add_executable(AIArmyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aiarmytest.cpp"
)

target_compile_features(AIArmyTest PRIVATE cxx_std_20)

target_include_directories(AIArmyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AIArmyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aiarmy COMMAND AIArmyTest)
