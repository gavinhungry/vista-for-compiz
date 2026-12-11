cmake_minimum_required (VERSION 3.17)
project (vista CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

find_package (Compiz REQUIRED)

include (CompizPlugin)

compiz_plugin (vista PLUGINDEPS composite opengl animation PKGDEPS gl cairo pangocairo xkbcommon)

# GCC marks template statics (from PluginClassHandler) as unique symbols,
# and a library with any is never unloaded: turning the plugin off and on
# again would keep running the old build.
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options (vista PRIVATE -fno-gnu-unique)
endif ()

enable_testing ()
find_package (PkgConfig REQUIRED)
pkg_check_modules (TEST_DEPS REQUIRED IMPORTED_TARGET glib-2.0 xkbcommon)
add_executable (vista_tests tests/tests.cpp src/layout.cpp src/nav.cpp src/search.cpp
                src/typing.cpp)
target_include_directories (vista_tests PRIVATE src)
target_link_libraries (vista_tests PRIVATE PkgConfig::TEST_DEPS)
add_test (NAME vista_tests COMMAND vista_tests)
