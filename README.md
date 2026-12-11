vista for Compiz
================

GNOME-style Activities Overview for Compiz, after vista for Windows. Press a
hotkey and
every window on the primary monitor's current workspace slides into a
zoomed-out grid.

This is an early work in progress: the plugin loads and the hotkey opens and
closes an (as yet empty) overview.

Usage
-----

| Action                           | Result                     |
| -------------------------------- | -------------------------- |
| Hotkey (default `Super+Shift+O`) | Open or close the overview |
| Esc, or any click                | Close the overview         |

Building
--------

Needs Compiz 0.9.14 and its development files, CMake and a C++ compiler.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build
```

By default this installs to `~/.compiz-1`. Enable "Vista" in CompizConfig
Settings Manager afterwards.

Development
-----------

`dev.sh` runs the plugin in compiz on a throwaway Xvfb display (`:9`), with
software OpenGL, so it can be tried without touching the real session:

```
./dev.sh build              build build/libvista.so
./dev.sh start              build, then start Xvfb, compiz and test windows
./dev.sh key super+shift+o  send keys
./dev.sh shot [file]        screenshot the display
./dev.sh log                print compiz's log
./dev.sh stop               stop it all
```

License
-------
This software is released under the terms of the **MIT license**. See `LICENSE`.
