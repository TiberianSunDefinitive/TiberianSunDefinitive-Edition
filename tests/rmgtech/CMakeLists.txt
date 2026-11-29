
add_executable(RmgTech
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgtechtest.cpp"
)

target_compile_features(RmgTech PRIVATE cxx_std_20)

# The game folder the source tree sits in; OPENTS_GAME_DIR overrides it. Without its rule files
# the rule scan is skipped.
target_compile_definitions(RmgTech PRIVATE RMGTECH_GAME_DIR="${CMAKE_SOURCE_DIR}/..")

target_include_directories(RmgTech PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgTech PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgtech COMMAND RmgTech)
