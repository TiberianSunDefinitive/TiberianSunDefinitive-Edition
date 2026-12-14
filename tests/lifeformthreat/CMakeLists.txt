add_executable(LifeformThreatTest
    "${CMAKE_CURRENT_SOURCE_DIR}/lifeformthreattest.cpp"
)

target_compile_features(LifeformThreatTest PRIVATE cxx_std_20)

target_include_directories(LifeformThreatTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LifeformThreatTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lifeformthreat COMMAND LifeformThreatTest)
