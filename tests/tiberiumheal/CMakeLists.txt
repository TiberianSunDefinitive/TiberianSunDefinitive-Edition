add_executable(TiberiumHealTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tiberiumhealtest.cpp"
)

target_compile_features(TiberiumHealTest PRIVATE cxx_std_20)

target_include_directories(TiberiumHealTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TiberiumHealTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tiberiumheal COMMAND TiberiumHealTest)
