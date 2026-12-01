# ParlorNet Play for Mac OS 9

This folder will hold the platform layer for a native Mac OS 9 program, built with Retro68's GCC for PowerPC. It is a stub for now. `platform_stub.c` has every function the core needs, empty, and it compiles and links with the core on every build, so the interface stays whole.

The platform draws with Apple's OpenGL itself, version 1.2.1 on Mac OS 9, which includes all of OpenGL 1.1's core. With `PN_GL_NATIVE` defined, `core/pn_gl.h` includes Apple's `gl.h`, and the core's calls are Apple's. The drawing contract in `docs/platform.md` keeps the core within OpenGL 1.1's core.

What it must fill in, from `core/platform.h`:

- the window and its AGL context, the event loop, and `pf_size`, `pf_redraw` and `pf_timer`, which call the core's `pn_frame` and `pn_timer`;
- the mouse and the keyboard, given to `pn_pointer`, `pn_wheel` and `pn_key`;
- the connection over Open Transport to the parlor's native port, with `pf_conn_open`, `pf_conn_send` and `pf_conn_close`, and the bytes read given to `pn_conn_bytes`. The port wants the opening line `PARLORNET/1` first, and each line the program sends ends with the line ending that the opening chose;
- storage in a preferences file, with `pf_store_get` and `pf_store_set`;
- sound with the Sound Manager (`pf_sound`), and the glyphs drawn with QuickDraw into an offscreen GWorld (`pf_glyphs`);
- typing, with `pf_text_begin`, `pf_text_place` and `pf_text_end` calling `pn_text`;
- `pf_has`, which answers no for the features a browser has and the Mac does not: the sign-in form, notifications, the address, the session, links and the parlor's files;
- the pointer's shape (`pf_cursor`), and what a screen reader can reach (`pf_mirror`, calling `pn_mirror`) where the system has a reader the program can serve;
- `pf_param`, which answers "reduce" for "motion" when the system asks for less motion.

The functions those features need (`pf_cred_`, `pf_push_`, `pf_route_`, `pf_session_`, `pf_fetch` and `pf_open_url`) stay empty, since the core never calls them on a platform without the feature.
