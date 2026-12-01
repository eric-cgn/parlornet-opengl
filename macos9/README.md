# ParlorNet Play for Mac OS 9

This folder holds the platform layer of a native Mac OS 9 program for PowerPC Macs. It is built with Retro68's GCC. It fills in `core/platform.h` with the Toolbox, Open Transport and Apple's OpenGL, and it runs the same core as the web build.

## Building

You need Docker. Run:

```
macos9/build.sh
```

The script builds in the Retro68 image that the project's other classic Mac programs use, pinned by digest, and leaves `ParlorNetPlay.bin` (MacBinary) in `build/macos9`. `RETRO68_IMAGE` names another image to use instead.

## What it has so far

- **The window.** It is a standard document window with a close box, a zoom box and a grow box. Its OpenGL context is made with AGL. The program asks for a double-buffered RGBA pixel format with an accelerated renderer first, with a 24-bit depth buffer, then 16 bits, then none. When no accelerated renderer will do, it asks again for any renderer, which is Apple's software renderer. The About box names the renderer it got.
- **The event loop.** It is `WaitNextEvent`. Every waiting event is handled before a frame is drawn, since a frame can take a while on a slow card. The program calls `pn_frame` when `pf_redraw` was called and `pn_timer` for the timers. It gives the mouse to `pn_pointer` and the keyboard to `pn_key`. The pointer's moves are found by asking where it is, since the system sends no event for a move. Mac OS 9 has no standard scroll wheel event, so `pn_wheel` is not called. The keys scroll.
- **The connection.** It is one Open Transport TCP endpoint, in synchronous non-blocking mode, which the event loop polls. The program first sends `PARLORNET/1` and a carriage return and line feed, and it ends every line it sends the same way. The parlor's address is asked in a dialog the first time the program runs. File > Parlor Address changes it. An address is a name or a number, with a port after a colon if the port is not 6501. A name is looked up before the connection starts, and the program waits for the answer.
- **Preferences.** They are in one file, `ParlorNet Play Preferences`, in the Preferences folder, with a `name=value` line for each.
- **Sound.** The program makes its eight sounds as 8-bit samples when it starts and plays each on a Sound Manager channel of its own. A Mac with no sound output plays nothing and the program goes on.
- **Glyphs.** QuickDraw draws each size and weight of text once, into an offscreen 1-bit GWorld at two to four times the size, and the program averages the pixels down to a coverage image. That gives smooth edges whether or not the system smooths its fonts. The faces are Helvetica, Times and Courier, which Mac OS 9 has as TrueType. The few characters that Mac Roman lacks, such as the triangles and the star, are drawn by hand.
- **The pointer.** It is the system's arrow, I-beam and crosshair, and a pointing hand, an open hand and a closed hand drawn in `cursor.c`.
- **Typing.** The core edits the text of a field itself, as it does when `pf_has(PF_TEXT)` is false, and the platform gives it the keys. Edit > Paste types the text on the clipboard into the field that has the keyboard.
- **Graphics detail.** `pf_param("detail")` answers `high`, which is where the native clients start. What the player picks in Settings comes first, and the program never changes it. Mac OS 9 has no setting for less motion, so `pf_param("motion")` answers nothing.
- **Features of a browser.** `pf_has` answers no to all of them. Mac OS 9 has no screen reader that the program can serve, so `pf_mirror`, `pf_say` and `pf_label` do nothing.

## Apple's headers

The Retro68 image has no headers for Open Transport, AGL or OpenGL, and no import library for AGL or OpenGL. The program does without them.

- `gl.c` looks up the calls it uses in the system's `OpenGLLibrary` when the program starts, with the Code Fragment Manager. The core's own `gl` calls are functions in `gl.c` that pass each call on to Apple's, so `PN_GL_NATIVE` is not defined. If `OpenGLLibrary` is missing, the program says so and quits.
- `net.c` declares the few Open Transport calls and structures it uses and links with the image's `OpenTransportLib` and `OpenTptInternetLib`. The library's calls that make something take a client context, which the link library for applications builds and the image does not have. `net.c` builds the block that Open Transport asks for.

## Files

- `main.c` is the program: the window, the menus, the event loop and the mouse.
- `gl.c`, `net.c`, `prefs.c`, `sound.c`, `glyphs.c`, `cursor.c` and `platform.c` call the Toolbox.
- `keys.c`, `timers.c`, `store.c`, `conn.c` and `charset.c` need no Toolbox. `test/test_mac.c` builds and runs them on any machine.
- `Play.r` has the resources, and `CMakeLists.txt` and `build.sh` the build.
