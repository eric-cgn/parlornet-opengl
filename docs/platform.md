# The platform interface

The core (`core/`) runs on any platform that fills in two headers. `core/pn_gl.h` lists the OpenGL 1.1 calls the core draws with, and `core/platform.h` lists everything else. The core calls nothing else of a platform's, and a platform reaches the core only through the `pn_` entry points at the end of `platform.h`. The web platform (`web/`) fills them in for browsers. A Mac OS 9 platform (`macos9/`) would fill them in with Apple's OpenGL, Open Transport and the Toolbox, and a Windows platform (`windows/`) with OpenGL 1.1, WGL and Winsock.

## Drawing: OpenGL 1.1's core

Everything the core draws is something OpenGL 1.1's core can draw. That is what Windows XP's `opengl32.dll` exports, and Apple's OpenGL 1.2.1 for Mac OS 9 has all of it. The core uses these calls, with GL's own names and arguments: `glMatrixMode`, `glLoadIdentity`, `glLoadMatrixf`, `glMultMatrixf`, `glPushMatrix`, `glPopMatrix`, `glTranslatef`, `glScalef`, `glRotatef`, `glOrtho`, `glFrustum`, `glViewport`, `glEnable`, `glDisable`, `glEnableClientState`, `glDisableClientState`, `glVertexPointer`, `glNormalPointer`, `glColorPointer`, `glTexCoordPointer`, `glDrawArrays`, `glDrawElements`, `glColor4f`, `glNormal3f`, `glLightfv`, `glLightModelfv`, `glMaterialfv`, `glMaterialf`, `glColorMaterial`, `glGenTextures`, `glDeleteTextures`, `glBindTexture`, `glTexImage2D`, `glTexSubImage2D`, `glTexParameteri`, `glTexEnvi`, `glBlendFunc`, `glDepthFunc`, `glDepthMask`, `glCullFace`, `glScissor`, `glClearColor`, `glClear`, `glColorMask` and `glFlush`.

The core keeps these rules, and a backend needs to do no more:

- Triangles come from client-side vertex arrays of floats. A vertex has a position, a normal and texture coordinates, and takes the current color from `glColor4f`.
- There are three matrices with their stacks: the modelview, the projection and the texture matrix.
- Lighting is per vertex, as GL does it. It is the light model's ambient term, at most two directional lights (`GL_LIGHT0` and `GL_LIGHT1`) with an infinite viewer, and the material's specular term. As in 1.1, the specular term is added before texturing, so a texture darkens it with the rest of the lit color. The core gives highlights only to what has no texture over it, such as checkers, tiles and dice around their marks, and draws painted boards matte. The current color is the ambient and diffuse material (`GL_COLOR_MATERIAL` with `GL_AMBIENT_AND_DIFFUSE`), and normals are kept unit length with `GL_NORMALIZE`.
- One texture unit is used, in `GL_MODULATE` or `GL_DECAL` mode, with no multitexturing. Textures are RGBA of unsigned bytes, and their sides are powers of two no larger than 1024. They are filtered with `GL_LINEAR` and wrapped with `GL_CLAMP`, with no mipmaps and no packed or BGRA formats. The core paints each picture into its texture inside a one-pixel gutter that copies the picture's edge, glyphs and a die's faces included, and keeps its texture coordinates inside the gutter. So the filter never reaches `GL_CLAMP`'s border color, and nothing bleeds from one picture into the next.
- Blending is `GL_SRC_ALPHA` over `GL_ONE_MINUS_SRC_ALPHA`. There is a depth test, back-face culling and a scissor box.
- Text is quads from a glyph atlas, a texture painted once for each size and weight.
- Nothing newer than OpenGL 1.1 is used: no `glDrawRangeElements`, no 3D textures, no imaging subset, no shaders of the core's own, no framebuffer objects, no float textures and no extensions of any kind.

The core paints every texture itself, with its own painter (`core/paint.c`), so a board, a tile or a die has the same pixels on every platform. Only the glyphs come from the platform, which draws them with its own fonts.

WebGL has no fixed function, so `web/pn_gl.js` emulates 1.1's exactly, specular term included, so a browser shows what Windows XP would. It has one shader, keeps the matrix stacks in JavaScript, works out the lighting per vertex in the shader, and copies the client-side arrays into buffers for each draw. WebGL has no `GL_CLAMP`, so it uses `CLAMP_TO_EDGE`, which gives the same pixels because the core never samples past its gutters. It is the only code in the project that calls WebGL. `test/test_boundary.py` checks that it implements every call in `pn_gl.h` and keeps the rules, that `pn_gl.h` has nothing newer than OpenGL 1.1, and that the core uses nothing `pn_gl.h` doesn't declare. The native tests draw through a GL that checks each texture and matrix stack.

## Everything else: `platform.h`

- **What it has.** `pf_has(feature)` says whether the platform has a feature only some platforms have: `PF_CREDENTIALS` (a sign-in form of its own, for password managers), `PF_PUSH` (notifications while the program is closed), `PF_ROUTE` (an address for each screen), `PF_SESSION` (a session kept between runs), `PF_FULLSCREEN`, `PF_LINKS` (opening an address in a browser) and `PF_FILES` (files the parlor serves beside the program, such as its color presets).
- **The surface.** `pf_size` gives its size in points and the device pixels to a point. `pf_redraw` asks for `pn_frame()` to be called soon.
- **The clock.** `pf_now_ms` and `pf_timer`, which calls `pn_timer(id)` once.
- **The connection.** `pf_conn_open`, `pf_conn_send` (one request line), `pf_conn_close` and `pf_conn_open_now`. The platform calls `pn_conn_up`, `pn_conn_bytes` and `pn_conn_down`.
- **Storage.** `pf_store_get` and `pf_store_set` keep small values between runs.
- **Sound.** `pf_sound` plays one of the `PF_SND_` sounds.
- **Full screen.** `pf_fullscreen` and `pf_is_fullscreen`, with `PF_FULLSCREEN`, which a platform has only where it can take the program full screen. Without it the core shows no full-screen button. A platform that can't, but knows how the player can get there another way, answers `pf_param("homescreen", ...)`, and the table's menu then says: "To play full screen on this device, add this page to the Home Screen." The web asks for full screen on the whole page, with the Fullscreen API and its `webkit` prefix where Safari needs it. Safari on an iPhone has no Fullscreen API for a page, so the web platform has no `PF_FULLSCREEN` there and gives that answer, and a program opened from the Home Screen has no browser bars to hide, so it has neither.
- **Typing.** With `PF_TEXT` the platform owns text entry, and the core only draws what it is told. `pf_text_begin(value, kind, max, label, x, y, w, h)` puts the platform's own text input over a rectangle in the core's points, with the field's text, the longest text it takes, a name for screen readers and what it is for (`kind`: 0 a line of text, 1 an email address, 2 a password or a code, which the core draws as dots, 3 a chat line). The core calls it while the tap that opened the field is still being handled, so a platform that gives its keyboard only to a focus made by a tap can do that. The platform owns the keyboard, the input method, selection, paste and composition. It calls `pn_text(value, caret)` as the text changes, with the text as the player sees it and the caret's place in bytes, and it sends Return as `pn_key(PN_K_ENTER, mods, 1)` and Escape as `pn_key(PN_K_ESC, mods, 1)`, where the last 1 says the key came from the input. Return commits the text and Escape cancels. `pf_text_place` moves the input when the field moves or the surface does, as when a keyboard covers part of it, and `pf_text_end` takes it away. The core never draws a native control and never composes keys itself. Without `PF_TEXT` the core takes printable keys, the editing keys and Return from `pn_key` and edits the field by them, with no selection, no paste and no composition. The web uses one real `<input>`, 16 points high at least so that a phone does not zoom the page, and follows the visual viewport so that the keyboard does not push the board off the screen. Mac OS 9 would use a TextEdit record or a dialog edit item in a window over the surface, and Windows a child EDIT control. The sign-in form below is separate for now and uses its own calls. It is meant to become a client of this one, with the password manager's fill as the only addition.
- **The pointer.** `pf_cursor` gives the pointer's shape over the surface, where the platform has one.
- **Screen readers.** `pf_say` speaks politely, and `pf_label` says what the surface shows. After a frame that changed them, `pf_mirror` lists the widgets a reader can reach, one line for each with its id, its kind and its name. A platform with a screen reader keeps a hidden copy of them, and calls `pn_mirror` when the reader reaches one or presses it.
- **Glyphs.** `pf_glyphs` draws the characters of one size, face and weight into a coverage image, once. The face is `PF_SANS` for the text or `PF_SERIF` for headings.
- **Links.** `pf_open_url` (with `PF_LINKS`).
- **What the platform was told.** `pf_param` gives a value the platform has, such as the address of the parlor's classic pages, or whether the system asks for less motion.
- **Files from the parlor.** `pf_fetch` asks for a file the parlor serves beside the program (with `PF_FILES`), and the platform answers with `pn_fetched`.
- **The sign-in form.** `pf_cred_open`, `pf_cred_place` and `pf_cred_close` (with `PF_CREDENTIALS`), and the platform calls `pn_cred_submit` or `pn_cred_cancel`. The core opens it for signing in, for a new password and for a password the server asks for, as when the password is changed, and draws the rest of the screen around it.
- **The address.** `pf_route_get` and `pf_route_set` (with `PF_ROUTE`), and the platform calls `pn_route`.
- **The session.** `pf_session_keep` and `pf_session_forget` (with `PF_SESSION`).
- **Notifications.** `pf_push_state`, `pf_push_on`, `pf_push_off` and `pf_push_kinds` (with `PF_PUSH`), answered through `pn_push_state` or `pn_push_error`.
- **What the client is.** `pf_client` gives the program's and the machine's names for `CLI PROG` and `CLI MACH`.

The platform calls the core with `pn_start`, `pn_frame`, `pn_timer`, the connection's three calls, `pn_pointer`, `pn_wheel`, `pn_key`, `pn_text`, `pn_resize`, `pn_visible`, `pn_route`, the sign-in form's two calls, the notifications' two calls, `pn_mirror` and `pn_fetched`.

## What the core costs a frame

The core counts what each frame costs. `gx_stats_last()` in `core/gfx.h` gives the draw calls, the vertices and triangles sent, an estimate of the pixels filled with overdraw counted, and the textures held. A rectangle or a glyph counts its own area, and a lit mesh counts the box its corners cover on the screen, shaded at 55%. A quad that is clipped or off the screen still counts, so a scrolling screen reads high. `pn_stats` gives the same numbers as one line of text. In the web build, `?stats` in the address draws that line at the bottom left, and `Module._pn_stats` reads it. The native tests check that a frame counts something.

These are the numbers for the program at version 0.2.4 in Chrome, at 1024 by 768 with one device pixel to a point, and at 390 by 844 points with two device pixels to a point (a phone). A game is measured with the bot at the start of the game, after one move, and with the table talk open over it. The sign-in screen at phone size was not measured, since the browser kept the session.

| Screen | Calls | Vertices | Triangles | Fill, million px | Textures | Largest | Held, MB |
|---|---|---|---|---|---|---|---|
| Sign in, 1024 by 768 | 38 | 1,908 | 1,066 | 2.4 | 12 | 1024 by 256 | 3.2 |
| Lobby, 1024 by 768 | 681 | 19,852 | 10,496 | 5.1 | 21 | 1024 by 256 | 5.0 |
| Lobby, phone | 673 | 23,264 | 14,006 | 18.1 | 18 | 1024 by 512 | 11.9 |
| Backgammon at the start, 1024 by 768 | 144 | 148,160 | 49,836 | 0.47 | 33 | 1024 by 1024 | 16.4 |
| Backgammon after a move | 148 | 148,088 | 49,812 | 0.48 | 34 | 1024 by 1024 | 16.6 |
| Backgammon with table talk | 230 | 150,120 | 50,842 | 1.7 | 35 | 1024 by 1024 | 16.6 |
| Backgammon at the start, phone | 148 | 148,562 | 50,290 | 0.57 | 32 | 1024 by 512 | 22.5 |
| Reversi at the start, 1024 by 768 | 57 | 20,762 | 7,268 | 0.40 | 39 | 1024 by 1024 | 22.4 |
| Reversi after a move | 66 | 30,014 | 10,352 | 0.42 | 34 | 1024 by 1024 | 22.4 |
| Reversi with table talk | 129 | 31,850 | 11,314 | 1.6 | 34 | 1024 by 1024 | 22.4 |
| Reversi at the start, phone | 65 | 30,390 | 10,728 | 0.62 | 37 | 1024 by 1024 | 29.3 |
| Grid Words at the start, 1024 by 768 | 72 | 7,346 | 3,004 | 0.26 | 40 | 1024 by 1024 | 18.2 |
| Grid Words with table talk | 121 | 8,760 | 3,824 | 1.5 | 40 | 1024 by 1024 | 18.2 |
| Grid Words at the start, phone | 72 | 7,902 | 3,560 | 0.67 | 50 | 1024 by 1024 | 35.7 |
| Cannon Fire at the start, 1024 by 768 | 91 | 18,308 | 6,704 | 0.24 | 44 | 1024 by 1024 | 22.9 |
| Cannon Fire after a shot | 92 | 18,278 | 6,694 | 0.23 | 43 | 1024 by 1024 | 18.7 |
| Cannon Fire with table talk | 211 | 21,052 | 7,970 | 1.5 | 43 | 1024 by 1024 | 18.7 |
| Cannon Fire at the start, phone | 94 | 18,882 | 7,298 | 0.73 | 44 | 1024 by 1024 | 31.6 |
| Rummy Tile Classic at the start, 1024 by 768 | 148 | 12,904 | 5,008 | 1.56 | 66 | 1024 by 1024 | 23.7 |
| Rummy Tile Classic with table talk | 211 | 14,612 | 5,926 | 2.8 | 66 | 1024 by 1024 | 23.7 |
| Rummy Tile Classic at the start, phone | 144 | 13,592 | 5,712 | 1.32 | 79 | 1024 by 1024 | 31.2 |

What costs the most, by what limit it hits:

- **Triangles and vertices.** Backgammon, by far, at about 50,000 triangles. The lit meshes dominate: every checker is a rounded disc of many segments, a die is a rounded box, and the board's frame and felt are meshes. The other four games send 3,000 to 14,000 triangles.
- **Draw calls.** The lobby, at about 680. Text quads dominate there, since a glyph run is one call for up to 128 glyphs and every line, name and label is one, and the rounded rectangles of its cards and buttons come next, each a fan and a ring. The games stay under 150 calls with the board and about 210 with a modal open.
- **Fill.** The lobby and the screens with a window open. The soft light behind the screens is two large textured quads, and a window adds its backdrop over the whole screen and its card. A window over a game adds about 1.2 million pixels at 1024 by 768 and about 2.5 million at phone size. The lobby's 18 million at phone size counts the cards that scroll off the screen.
- **Textures.** Between 12 and 79 are alive at once, from 3 to 36 MB as RGBA. The glyph atlases are 1024 wide and 256 or 512 high, one for each size and weight in use, and the boards, the tiles and the icons are painted by the core's own painter, up to 1024 by 1024.

## Textures and the oldest graphics cards

The largest texture the core makes is 1024 by 1024, a painted board or the face of a mesh, and the glyph atlases are 1024 wide, up to 1024 high. The drawing contract allows sides up to 1024. A card limited to 256 by 256, such as a 3dfx Voodoo, or a workstation with no texture hardware, could not run it as it is. The core could fall back to 256-pixel textures, in two parts. The painted textures would be made at 256 by 256 for the card, a quarter of a side, which the painter already allows since it paints at whatever size is asked, and the pictures would be softer. Or a large picture would be cut into 256-pixel tiles, with the quads of a mesh split along them, which costs a draw call and a texture change for each tile, up to 16 for a board. The glyph atlas would become several textures of 256 by 256, each holding a set of glyphs at one size, and a glyph run would be split where the texture changes. That costs about three times as many draw calls for text, and the code for pages in `core/text.c` and for splitting runs in `core/gfx.c`. A card with no texture hardware would need the text and the boards drawn by the platform's software rasterizer into the frame, which the core does not do. Nothing was changed for this.

## C89

The portable core and the renderer (`core/`) are C89, for the compilers of the systems of 25 to 30 years ago: Sun's cc, SGI's MIPSpro, HP's cc, IBM's xlc, DEC's cc for Alpha, Visual C++ 6, Watcom for OS/2 and BeOS's gcc. CI compiles every file of `core/` with `-std=c89 -pedantic -Wall -Wextra -Werror` and also with `-Wdeclaration-after-statement`, `-Woverlength-strings` and `-Wvla`, with gcc and clang, and a test does the same. The core uses no `//` comments, no `long long`, no `stdint.h`, no `inline`, no variable-length arrays, no designated initializers and no compound literals, no `snprintf` (it has its own `s_fmt`), no C99 math (`roundf`, `fminf` and the like), and no string literal over 509 characters. It uses `long` for numbers that may pass 16 bits and assumes 32-bit `int`. The platform layers (`web/`, `macos9/`, `windows/`, `x11/`) use what their own toolchains need, and the stubs are built as C99 with the core's tests.
