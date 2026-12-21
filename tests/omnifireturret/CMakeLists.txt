add_executable(OmniFireTurretTest
    "${CMAKE_CURRENT_SOURCE_DIR}/omnifireturrettest.cpp"
)

target_compile_features(OmniFireTurretTest PRIVATE cxx_std_20)

target_include_directories(OmniFireTurretTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(OmniFireTurretTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME omnifireturret COMMAND OmniFireTurretTest)
