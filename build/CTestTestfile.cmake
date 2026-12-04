# CMake generated Testfile for 
# Source directory: /mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter
# Build directory: /mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/build
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(p2_regression "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/build/test_p2")
set_tests_properties(p2_regression PROPERTIES  WORKING_DIRECTORY "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/build" _BACKTRACE_TRIPLES "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/CMakeLists.txt;120;add_test;/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/CMakeLists.txt;0;")
add_test(p3_tool_loop "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/build/test_loop")
set_tests_properties(p3_tool_loop PROPERTIES  WORKING_DIRECTORY "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/build" _BACKTRACE_TRIPLES "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/CMakeLists.txt;124;add_test;/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/CMakeLists.txt;0;")
add_test(final "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/build/test_final")
set_tests_properties(final PROPERTIES  WORKING_DIRECTORY "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/build" _BACKTRACE_TRIPLES "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/CMakeLists.txt;128;add_test;/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/CMakeLists.txt;0;")
add_test(e2e "bash" "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/tests/e2e/run_e2e.sh" "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/build/miniharness")
set_tests_properties(e2e PROPERTIES  WORKING_DIRECTORY "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter" _BACKTRACE_TRIPLES "/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/CMakeLists.txt;147;add_test;/mnt/c/Users/Admin-C/Desktop/wifecode/Final_starter/CMakeLists.txt;0;")
