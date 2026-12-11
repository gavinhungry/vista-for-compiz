cmake_minimum_required (VERSION 3.17)
project (vista CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

find_package (Compiz REQUIRED)

include (CompizPlugin)

compiz_plugin (vista PLUGINDEPS composite opengl animation PKGDEPS gl cairo pangocairo)

# The commit being built, checked on every build.
set (VERSION_DIR ${CMAKE_BINARY_DIR}/version)
add_custom_target (vista_version
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
          -DOUTPUT=${VERSION_DIR}/vista_version.h
          -P ${CMAKE_SOURCE_DIR}/cmake/version.cmake
  BYPRODUCTS ${VERSION_DIR}/vista_version.h)
add_dependencies (vista vista_version)

# GCC marks template statics (from PluginClassHandler) as unique symbols,
# and a library with any is never unloaded: turning the plugin off and on
# again would keep running the old build.
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options (vista PRIVATE -fno-gnu-unique)
endif ()
target_include_directories (vista PRIVATE ${VERSION_DIR})

enable_testing ()
add_executable (vista_tests tests/tests.cpp src/layout.cpp src/nav.cpp)
target_include_directories (vista_tests PRIVATE src)
add_test (NAME vista_tests COMMAND vista_tests)
