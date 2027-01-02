add_executable(shpmetatest
    shpmetatest.cpp
)
target_include_directories(shpmetatest PRIVATE ${CMAKE_SOURCE_DIR}/code)
target_compile_definitions(shpmetatest PRIVATE OPENTS_SOURCE_DIR_FOR_TEST="${CMAKE_SOURCE_DIR}")
target_compile_features(shpmetatest PRIVATE cxx_std_20)
add_test(NAME shpmetatest COMMAND shpmetatest)
