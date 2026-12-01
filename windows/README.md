# ParlorNet Play for Windows

This folder will hold the platform layer for a native Windows program that runs as far back as Windows XP. It is a stub for now. `platform_stub.c` has every function the core needs, empty, and it compiles and links with the core on every build (with the system's C compiler, as the Mac OS 9 stub does), so the interface stays whole.

The platform draws with the OpenGL 1.1 that `opengl32.dll` exports, which is what Windows XP's own GDI Generic renderer has. With `PN_GL_NATIVE` defined, `core/pn_gl.h` includes the system's `gl.h`, and the core's calls are its own. The drawing contract in `docs/platform.md` keeps the core within OpenGL 1.1's core.

What it must fill in, from `core/platform.h`:

- the window and its WGL context, the message loop, and `pf_size`, `pf_redraw` and `pf_timer`, which call the core's `pn_frame` and `pn_timer`;
- the mouse, the keyboard and the touch screen, given to `pn_pointer`, `pn_wheel` and `pn_key`;
- the connection over Winsock to the parlor's native port, with `pf_conn_open`, `pf_conn_send` and `pf_conn_close`, and the bytes read given to `pn_conn_bytes`. The port wants the opening line `PARLORNET/1` first, and each line the program sends ends with the line ending that the opening chose;
- storage in a settings file or the registry, with `pf_store_get` and `pf_store_set`;
- sound with `PlaySound` or waveOut (`pf_sound`), and the glyphs drawn with GDI into a DIB section (`pf_glyphs`);
- typing, with an input method's composition (IMM) feeding `pn_text` through `pf_text_begin`, `pf_text_place` and `pf_text_end`;
- full screen (`pf_fullscreen`) and links in the user's browser (`pf_open_url`, with `ShellExecute`);
- `pf_has`, which answers yes for full screen and links, and no for the sign-in form, notifications, the address, the session and the parlor's files, which only a browser has;
- the pointer's shape (`pf_cursor`), and what a screen reader can reach (`pf_mirror`, calling `pn_mirror`) where the system has a reader the program can serve;
- `pf_param`, which answers "reduce" for "motion" when the system asks for less motion.
