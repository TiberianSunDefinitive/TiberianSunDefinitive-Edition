add_executable(AIAttackTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aiattacktest.cpp"
)

target_compile_features(AIAttackTest PRIVATE cxx_std_20)

target_include_directories(AIAttackTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AIAttackTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aiattack COMMAND AIAttackTest)
