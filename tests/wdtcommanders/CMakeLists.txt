# The tour's commander seating (wdtcommanders.h) is header-only; aiprofile.h is included to check it against the
# commander roster and the choice values Match_Start reads.
add_executable(wdtcommanderstest wdtcommanderstest.cpp)
target_include_directories(wdtcommanderstest PRIVATE ${CMAKE_SOURCE_DIR}/code)
target_compile_features(wdtcommanderstest PRIVATE cxx_std_20)
set_target_properties(wdtcommanderstest PROPERTIES FOLDER "Tests")
add_test(NAME wdtcommanders COMMAND wdtcommanderstest)
