add_executable(TrailerCadenceTest
    "${CMAKE_CURRENT_SOURCE_DIR}/trailercadencetest.cpp"
)

target_compile_features(TrailerCadenceTest PRIVATE cxx_std_20)

target_include_directories(TrailerCadenceTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TrailerCadenceTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME trailercadence COMMAND TrailerCadenceTest)
