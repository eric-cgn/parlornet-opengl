# ParlorNet Play for X11

This folder will hold the platform layer for a native program on X11 systems: Sun, SGI, HP, IBM and DEC workstations, and Linux and the BSDs. It is a stub for now. `platform_stub.c` has every function the core needs, empty, with a comment on what each would use, and it compiles and links with the core on every build (with the system's C compiler, as the Mac OS 9 and Windows stubs do), so the interface stays whole.

The platform draws with the system's OpenGL through GLX. With `PN_GL_NATIVE` defined, `core/pn_gl.h` includes the system's `gl.h`, and the core's calls are its own. The drawing contract in `docs/platform.md` keeps the core within OpenGL 1.1's core, which is what the workstation vendors' OpenGL 1.1 and Mesa have. The core is C89, for those vendors' compilers.

What it must fill in, from `core/platform.h`:

- the display and the window with a GLX context, the event loop, and `pf_size`, `pf_redraw` and `pf_timer`, which call the core's `pn_frame` and `pn_timer`;
- the mouse and the keyboard, given to `pn_pointer`, `pn_wheel` and `pn_key`, with the window's size changes given to `pn_resize`;
- the connection over a socket to the parlor's native port, with `pf_conn_open`, `pf_conn_send` and `pf_conn_close`, and the bytes read given to `pn_conn_bytes`. The port wants the opening line `PARLORNET/1` first, and each line the program sends ends with the line ending that the opening chose;
- storage in a settings file in the home directory, with `pf_store_get` and `pf_store_set`;
- the glyphs, drawn with Xft or core X fonts into a coverage image (`pf_glyphs`);
- typing, with XIM and XIC feeding `pn_text` through `pf_text_begin`, `pf_text_place` and `pf_text_end`, as `docs/platform.md` describes;
- full screen (`pf_fullscreen`, with the window manager's `_NET_WM_STATE_FULLSCREEN`) and links in the user's browser (`pf_open_url`, with `xdg-open`);
- `pf_has`, which answers yes for full screen, links and native text entry, and no for the sign-in form, notifications, the address, the session and the parlor's files, which only a browser has;
- the pointer's shape (`pf_cursor`);
- `pf_param`, which answers "reduce" for "motion" only where the system says so.
