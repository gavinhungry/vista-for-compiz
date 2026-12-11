cmake_minimum_required (VERSION 3.17)
project (vista CXX)

find_package (Compiz REQUIRED)

include (CompizPlugin)

compiz_plugin (vista PLUGINDEPS composite opengl)
