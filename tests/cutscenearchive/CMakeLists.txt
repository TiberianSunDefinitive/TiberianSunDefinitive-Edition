# The cutscene archive's rules are plain C++ and are compiled straight into the harness. They live
# outside code/ so that the recursive glob building OpenTS cannot pick this target's entry point up.
add_executable(CutsceneArchiveTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cutscenearchivetest.cpp"
    "${CMAKE_SOURCE_DIR}/code/cutscenearchive.cpp"
)

target_compile_features(CutsceneArchiveTest PRIVATE cxx_std_20)

target_include_directories(CutsceneArchiveTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CutsceneArchiveTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cutscenearchive COMMAND CutsceneArchiveTest)
