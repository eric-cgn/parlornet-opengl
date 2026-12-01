# ParlorNet Play for Mac OS 9

This folder holds the platform layer of a native Mac OS 9 program for PowerPC Macs. It is built with Retro68's GCC. It fills in `core/platform.h` with the Toolbox, Open Transport and Apple's OpenGL, and it runs the same core as the web build.

## Building

You need Docker and Python 3. Run:

```
macos9/build.sh
```

The script builds in the Retro68 image that the project's other classic Mac programs use, pinned by digest. `RETRO68_IMAGE` names another image to use instead. It leaves the program in `build/macos9/release` as `ParlorNetPlay.bin` (MacBinary), `ParlorNetPlay.hqx` (BinHex) and `ParlorNetPlay.dsk` (an 800K disk image), with their SHA-256 sums in `SHA256SUMS`. The files are dated to the last commit, so the same source gives the same files. `tools/binhex4.py` and `tools/patcher_dates.py` are the same tools that the GameMaster rulebooks are packaged with.

The core is compiled as C99 with `-pedantic -Wall -Wextra -Werror`, as the tests do. The platform files are compiled with `-Wall -Wextra -Werror`.

## What the program does

- **The window.** It is a standard document window with a close box, a zoom box and a grow box. Its OpenGL context is made with AGL. The program asks for a double-buffered RGBA pixel format with an accelerated renderer first, with a 24-bit depth buffer, then 16 bits, then none. When no accelerated renderer will do, it asks again for any renderer, which is Apple's software renderer. The About box names the renderer it got and says whether the pixel format is double buffered and accelerated and how deep its depth buffer is.
- **The event loop.** It is `WaitNextEvent`. Every waiting event is handled before a frame is drawn, since a frame can take a while on a slow card. The program calls `pn_frame` when `pf_redraw` was called and `pn_timer` for the timers. It gives the mouse to `pn_pointer` and the keyboard to `pn_key`. The pointer's moves are found by asking where it is, since the system sends no event for a move. A press that no mouse-down event reported is found the same way, by asking the button. Mac OS 9 has no standard scroll wheel event, so `pn_wheel` is not called. The platform answers yes to `PF_SCROLL_BY_HAND`, so a drag scrolls a scroll area and the arrow keys, Page Up, Page Down, Home and End scroll the area under the pointer. Command-D turns on a report in the title bar of the last mouse event, where it was on the screen and in the window, and what the core was given. The title is set when an event comes, at most once a second.
- **The connection.** It is one Open Transport TCP endpoint, in synchronous non-blocking mode, which the event loop polls. The program first sends `PARLORNET/1` and a carriage return and line feed, and it ends every line it sends the same way. A first launch connects to `parlornet.org` on port 6501, and File > Parlor Address changes the address and keeps the choice in the preferences. An address is a name or a number, with a port after a colon if the port is not 6501. A name is looked up with Open Transport's asynchronous call, so the program keeps drawing and handling events while it waits. The connect screen says "Looking up" and the name, and then "Connecting to" and the name. When the name is not found, or the lookup takes more than 20 seconds, it says that it cannot find the name and asks the player to check the network connection, and Try again starts over.
- **Preferences.** They are in one file, `ParlorNet Play Preferences`, in the Preferences folder, with a `name=value` line for each.
- **Sound.** The program makes its eight sounds as 8-bit samples when it starts and plays each on a Sound Manager channel of its own. A Mac with no sound output plays nothing and the program goes on.
- **Glyphs.** QuickDraw draws each size and weight of text once, into an offscreen 1-bit GWorld at two to four times the size, and the program averages the pixels down to a coverage image. That gives smooth edges whether or not the system smooths its fonts. The faces are Helvetica, Times and Courier, which Mac OS 9 has as TrueType. The few characters that Mac Roman lacks, such as the triangles and the star, are drawn by hand.
- **Typing.** The core edits the text of a field itself, as it does when `pf_has(PF_TEXT)` is false, and the platform gives it the keys. Edit > Paste types the text on the clipboard into the field that has the keyboard.
- **The pointer.** Some OpenGL drivers cut a box out of the frame around the system's pointer, so that the pointer can show through. While the pointer is over the contents of the window, the program hides the system's pointer and draws its own into the frame, after the core's frame and before the swap. The shapes are an arrow, a pointing hand, an open hand, a closed hand, a crosshair and an I-beam, each made of one-pixel-high rectangles from the pictures in `shapes.c`. The system's pointer comes back when the pointer leaves the window, when a menu or a dialog opens, when the window is not the active one or the program is in the background, and when the program quits. Each move of the pointer needs a new frame, since the frame holds the pointer.
- **The readout.** A panel in the top right corner of the frame, drawn by the core from the text the program gives it with `pn_readout`, shows once a second the frames a second, the milliseconds a frame, the detail step, the core's draw calls and triangles for a frame, the redraw requests a second, the renderer and the pixel format, and what the driver of the PowerBook Air looks at when it shows the window's own pixels instead of the frame. Frames are counted when the program swaps, and the requests for a frame are counted apart, so a program that idles shows no frames and no requests. The clock is the system's tick, so one frame is measured to a sixtieth of a second and a second of them is averaged. View > Show Frame Rate, or Command-F, turns it off and on, and the choice is kept in the preferences. It is on until it is turned off.
- **The window's color.** What the Toolbox paints in the window, and what some OpenGL drivers show while a menu is down or another window is over this one, is the color of the core's background. It is not white.
- **Menus and dialogs.** After a menu, an alert or a dialog, and after an update or an activate event, the program draws a whole frame. It tells the context about the window (`aglUpdateContext`) only when the window's size, place or visible region really changed.
- **Graphics detail.** `pf_param("detail")` answers `high`, which is where the native clients start. What the player picks in Settings is kept in the preferences and comes first. The program never changes it. Mac OS 9 has no setting for less motion, so `pf_param("motion")` answers nothing.
- **Full screen.** View > Enter Full Screen, or Option-Command-F, fills the screen at its current size, without changing the display's mode. The program draws into a second window that has no frame and no title bar, laid over the whole main screen, and the context is moved to it. The core lays the screen out again through `pf_size`. The menu bar is hidden while it is up: the system's `HideMenuBar` is used where InterfaceLib has it, and otherwise the bar's rectangle joins the gray region and the bar's height is set to 0, the way programs have always done it. The Air's OpenGL driver has no full-screen drawable, so `aglSetFullScreen` is not used, and a window of the screen's size that is the front window keeps what the driver watches the same. In full screen Escape, which the core did not use, and Command-period leave it, and so do Option-Command-F and the table's own full-screen button. Command-Q, Command-F for the readout and Command-L for the parlor's address still work with the menu bar hidden. The choice is kept in the preferences, so the program starts in full screen again when it was left in it. The menu bar comes back when full screen ends, when the program is put in the background and when it quits. When the program is ended by Force Quit while it is full screen, nothing can put the menu bar back, so the next start of the program does it, and a restart does too.
- **Features of a browser.** `pf_has` answers no to all of them. Mac OS 9 has no screen reader that the program can serve, so `pf_mirror`, `pf_say` and `pf_label` do nothing. Links are not opened.

## Apple's headers

The Retro68 image has no headers for Open Transport, AGL or OpenGL, and no import library for AGL or OpenGL. The program does without them.

- `gl.c` looks up the calls it uses in the system's `OpenGLLibrary` when the program starts, with the Code Fragment Manager. The core's own `gl` calls are functions in `gl.c` that pass each call on to Apple's, so `PN_GL_NATIVE` is not defined. If `OpenGLLibrary` is missing, the program says so and quits.
- `net.c` declares the few Open Transport calls and structures it uses and links with the image's `OpenTransportLib` and `OpenTptInternetLib`. The library's calls that make something take a client context, which the link library for applications builds and the image does not have. `net.c` builds the block that Open Transport asks for.

## Files

- `main.c` is the program: the window, the menus, the event loop and the mouse.
- `gl.c`, `net.c`, `prefs.c`, `sound.c`, `glyphs.c`, `cursor.c` and `platform.c` are the parts that call the Toolbox.
- `keys.c`, `timers.c`, `store.c`, `conn.c`, `charset.c`, `shapes.c` and `watch.c` need no Toolbox. `test/test_mac.c` builds and runs them on any machine.
- `Play.r` has the resources, and `CMakeLists.txt` and `build.sh` the build.

## What has been tested

The program has run in QEMU's emulated Power Mac with Mac OS 9.2.2, which has Apple's software renderer only (its name is Generic). There it signed up and signed in at a ParlorNet server built from the server's dev branch, played a whole game of Reversi against the bot with the mouse, typed with the keyboard, played its sounds and quit cleanly. The High and Low steps of Graphics detail ran there.

Nothing has run on a real Mac or a real graphics card. The accelerated path, the drivers of the Rage 128 and the Rage Pro, and the Extreme step are untested, and so is the Low step on a real card.
