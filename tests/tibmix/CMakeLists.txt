add_executable(TibMixTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tibmixtest.cpp"
)

target_compile_features(TibMixTest PRIVATE cxx_std_20)

target_include_directories(TibMixTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TibMixTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tibmix COMMAND TibMixTest)
