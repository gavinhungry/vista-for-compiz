cmake_minimum_required (VERSION 3.17)
project (vista CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

find_package (Compiz REQUIRED)

include (CompizPlugin)

compiz_plugin (vista PLUGINDEPS composite opengl animation PKGDEPS gl cairo pangocairo)

# GCC marks template statics (from PluginClassHandler) as unique symbols,
# and a library with any is never unloaded: turning the plugin off and on
# again would keep running the old build.
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options (vista PRIVATE -fno-gnu-unique)
endif ()

enable_testing ()
add_executable (vista_tests tests/tests.cpp src/layout.cpp src/nav.cpp)
target_include_directories (vista_tests PRIVATE src)
add_test (NAME vista_tests COMMAND vista_tests)
