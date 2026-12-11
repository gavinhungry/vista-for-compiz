vista for Compiz
================

GNOME-style Activities Overview for Compiz, after vista for Windows. Press a
hotkey and every window on the primary monitor's current workspace slides into
a zoomed-out grid over a blurred copy of your wallpaper.

Features
--------

- Live window previews that keep updating while the overview is open.
- Smooth animation from each window's real position into a natural layout,
  as in GNOME.
- Blurred, dimmed wallpaper across the primary monitor.
- Minimized windows shown as cards with their icon and title, restored when
  picked.
- Middle-click to close a window. If it asks first (say, to save changes),
  the overview gives way to the question.
- Windows that open, close or resize while the overview is open are added,
  removed or laid out again.

Not yet: typing to filter windows.

Usage
-----

| Action                           | Result                           |
| -------------------------------- | -------------------------------- |
| Hotkey (default `Super+Shift+O`) | Open or close the overview       |
| Click a window                   | Switch to it                     |
| Middle-click a window            | Close it                         |
| Arrow keys                       | Pick a window with the keyboard  |
| Tab / Shift+Tab                  | Next / previous window           |
| Enter                            | Pick first window / switch to it |
| Esc                              | Close the overview               |
| Right-click or background        | Close the overview               |

Configuration
-------------

In CompizConfig Settings Manager, under "Vista":

| Option                 | Default         | Description                                 |
| ---------------------- | --------------- | ------------------------------------------- |
| Open Overview (key)    | `Super+Shift+O` | Key that opens or closes the overview       |
| Open Overview (edge)   | none            | Screen edge or corner that does the same    |
| Windows                | `any`           | A window match to further limit the windows |
| Show Minimized Windows | on              | Show minimized windows as cards             |
| Animations             | on              | Animate opening, closing and hover          |
| Smooth Window Scaling  | on              | Shrink windows smoothly (see below)         |
| Show Build ID          | off             | Show the commit built from, bottom right    |

With Smooth Window Scaling, each shrunk window is drawn at full size
offscreen, then scaled down as one picture, so its text and decoration stay
smooth. Turn it off if windows don't show in the overview, and look for
`vista` lines in compiz's log.

Only normal windows and dialogs that don't belong to another window are shown,
and only those on the primary monitor's current workspace. The primary
monitor is RandR's primary output, or the first one if none is set.

Building
--------

Needs Compiz 0.9.14 and its development files (with the animation plugin),
cairo, pango, CMake and a C++17 compiler.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build
```

By default this installs to `~/.compiz-1`. Enable "Vista" in CompizConfig
Settings Manager afterwards. After installing an update, untick and tick it
again to load the new build. Compiz's log names the commit
each build came from (`vista f1cef40`), and so does the overview with "Show
Build ID" on; `-dirty` means it had uncommitted changes.

Development
-----------

`dev.sh` runs the plugin in compiz on a throwaway Xvfb display (`:9`), with
software OpenGL, a wallpaper and a few test windows (one minimized), so it can
be tried without touching the real session. Compiz loads its default plugins
there too, with settings kept in memory only.

```
./dev.sh build              build build/libvista.so
./dev.sh test               build, then run the unit tests
./dev.sh install            build, then install to ~/.compiz-1
./dev.sh start              build, then start Xvfb, compiz and test windows
./dev.sh key super+shift+o  send keys
./dev.sh run xdotool ...    run a command on the test display
./dev.sh shot [file]        screenshot the display
./dev.sh log                print compiz's log
./dev.sh stop               stop it all
```

The layout, easing and keyboard navigation don't depend on Compiz, and are
covered by the tests in `tests/`.

License
-------
This software is released under the terms of the **MIT license**. See `LICENSE`.
