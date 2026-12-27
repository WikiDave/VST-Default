add_executable(PunchDspTest PunchDspTest.cpp)
target_include_directories(PunchDspTest PRIVATE ../plugins/Punch)
add_test(NAME PunchDsp COMMAND PunchDspTest)
