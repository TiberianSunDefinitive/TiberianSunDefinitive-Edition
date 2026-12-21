add_executable(ScenVarStoreTest
    "${CMAKE_CURRENT_SOURCE_DIR}/scenvarstoretest.cpp"
)

target_compile_features(ScenVarStoreTest PRIVATE cxx_std_20)

target_include_directories(ScenVarStoreTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ScenVarStoreTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME scenvarstore COMMAND ScenVarStoreTest)
