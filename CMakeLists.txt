cmake_minimum_required (VERSION 3.17)
project (vista CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

find_package (Compiz REQUIRED)

include (CompizPlugin)

compiz_plugin (vista PLUGINDEPS composite opengl animation PKGDEPS gl cairo pangocairo xkbcommon)
target_compile_definitions (vista PRIVATE GL_GLEXT_PROTOTYPES)

# Compiz's local schema compilation rule can omit the generated XML from
# its dependencies, leaving GSettings unaware of newly added options.
if (TARGET compiz_gsettings_compile_local AND TARGET vista_gsettings_schema)
  set (schema_dir "${CMAKE_BINARY_DIR}/generated/glib-2.0/schemas")
  add_custom_command (OUTPUT "${schema_dir}/gschemas.compiled" APPEND
                      DEPENDS "${schema_dir}/org.compiz.vista.gschema.xml")
  add_dependencies (compiz_gsettings_compile_local vista_gsettings_schema)
endif ()

# GCC marks template statics (from PluginClassHandler) as unique symbols,
# and a library with any is never unloaded: turning the plugin off and on
# again would keep running the old build.
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  target_compile_options (vista PRIVATE -fno-gnu-unique)
endif ()

# CCSM's icon for the plugin, found by name through the icon theme: beside
# the stock plugins' for a system-wide install, or the user's own icons for
# a local one (Compiz's default).
if (COMPIZ_PLUGIN_INSTALL_TYPE STREQUAL "local")
  if (DEFINED ENV{XDG_DATA_HOME})
    set (ICON_DATADIR $ENV{XDG_DATA_HOME})
  else ()
    set (ICON_DATADIR $ENV{HOME}/.local/share)
  endif ()
  set (ICON_DIR ${ICON_DATADIR}/icons/hicolor/scalable/apps)
else ()
  get_filename_component (ICON_DATADIR ${PLUGIN_XMLDIR} DIRECTORY)
  set (ICON_DIR ${ICON_DATADIR}/ccsm/icons/hicolor/scalable/apps)
endif ()
install (FILES icons/plugin-vista.svg DESTINATION ${ICON_DIR})

enable_testing ()
find_package (PkgConfig REQUIRED)
pkg_check_modules (TEST_DEPS REQUIRED IMPORTED_TARGET glib-2.0 xkbcommon)
add_executable (vista_tests tests/tests.cpp src/layout.cpp src/nav.cpp src/search.cpp
                src/typing.cpp)
target_include_directories (vista_tests PRIVATE src)
target_link_libraries (vista_tests PRIVATE PkgConfig::TEST_DEPS)
add_test (NAME vista_tests COMMAND vista_tests)
