add_executable(LifeSound
    "${CMAKE_CURRENT_SOURCE_DIR}/lifesoundtest.cpp"
)

target_compile_features(LifeSound PRIVATE cxx_std_20)

target_include_directories(LifeSound PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LifeSound PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lifesound COMMAND LifeSound)
