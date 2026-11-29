# Plays a folder of VQA movies through VQALib and checks every colour mode 4 frame against the raw
# frame path. It reads game data, so it is built with the tests but not registered with CTest.
add_executable(VqaCorpus
    "${CMAKE_CURRENT_SOURCE_DIR}/vqacorpus.cpp"
    "${CMAKE_SOURCE_DIR}/code/vqaraw.cpp"
    "${CMAKE_SOURCE_DIR}/code/lcw.cpp"
    "${CMAKE_SOURCE_DIR}/code/unvqdec.cpp"
)

target_compile_features(VqaCorpus PRIVATE cxx_std_20)

target_include_directories(VqaCorpus PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_compile_definitions(VqaCorpus PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(VqaCorpus PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
)

target_link_libraries(VqaCorpus PRIVATE VQALib kernel32 user32 shell32 winmm dsound)

set_target_properties(VqaCorpus PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
