# The holotable skin of the flat shell pages (shellskin.h) is header-only and has no engine dependencies. Its checks
# are built into the holotext harness: an executable of their own was taken by Windows Defender's machine-learning
# scan as malware (a false positive) and never ran. The entry point stays out of code/ so the recursive glob
# building OpenTS cannot pick it up.
target_sources(HoloTextTest PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/shellskintest.cpp"
)

add_test(NAME shellskin COMMAND HoloTextTest skin)
