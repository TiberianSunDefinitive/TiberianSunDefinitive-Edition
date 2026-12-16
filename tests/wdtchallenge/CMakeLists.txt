# The tour challenges (wdtchallenge.h) are header-only. Run with two arguments to judge one recorded battle:
#   wdtchallengetest "Blitz,18" "won=1 seconds=761 slost=0 ulost=3 kills=25 air=0 def=0 built=9 harvested=12000 elite=2"
add_executable(wdtchallengetest wdtchallengetest.cpp)
target_include_directories(wdtchallengetest PRIVATE ${CMAKE_SOURCE_DIR}/code)
target_compile_features(wdtchallengetest PRIVATE cxx_std_20)
set_target_properties(wdtchallengetest PROPERTIES FOLDER "Tests")
add_test(NAME wdtchallenge COMMAND wdtchallengetest)
