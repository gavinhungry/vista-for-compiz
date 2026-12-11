cmake_minimum_required (VERSION 3.17)
project (vista CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

find_package (Compiz REQUIRED)

include (CompizPlugin)

compiz_plugin (vista PLUGINDEPS composite opengl animation PKGDEPS gl cairo pangocairo)

enable_testing ()
add_executable (vista_tests tests/tests.cpp src/layout.cpp src/nav.cpp)
target_include_directories (vista_tests PRIVATE src)
add_test (NAME vista_tests COMMAND vista_tests)
