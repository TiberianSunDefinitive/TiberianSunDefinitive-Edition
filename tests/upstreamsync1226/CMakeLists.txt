cmake_minimum_required(VERSION 3.23)

add_executable(UpstreamSync1226Test upstreamsync1226test.cpp)
target_include_directories(UpstreamSync1226Test PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_features(UpstreamSync1226Test PRIVATE cxx_std_20)
set_target_properties(UpstreamSync1226Test PROPERTIES FOLDER "Tests")
add_test(NAME upstreamsync1226 COMMAND UpstreamSync1226Test)
