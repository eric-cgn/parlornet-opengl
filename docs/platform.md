# The platform interface

The core (`core/`) runs on any platform that fills in two headers. `core/pn_gl.h` lists the OpenGL 1.1 calls the core draws with, and `core/platform.h` lists everything else. The core calls nothing else of a platform's, and a platform reaches the core only through the `pn_` entry points at the end of `platform.h`. The web platform (`web/`) fills them in for browsers. The Mac OS 9 platform (`macos9/`) fills them in with Apple's OpenGL, Open Transport and the Toolbox, The Windows and X11 folders (`windows/`, `x11/`) hold stubs that compile and link with the core.

## Drawing: OpenGL 1.1's core

Everything the core draws is something OpenGL 1.1's core can draw. That is what Windows XP's `opengl32.dll` exports, and Apple's OpenGL 1.2.1 for Mac OS 9 has all of it. The core uses these calls, with GL's own names and arguments: `glMatrixMode`, `glLoadIdentity`, `glLoadMatrixf`, `glMultMatrixf`, `glPushMatrix`, `glPopMatrix`, `glTranslatef`, `glScalef`, `glRotatef`, `glOrtho`, `glFrustum`, `glViewport`, `glEnable`, `glDisable`, `glEnableClientState`, `glDisableClientState`, `glVertexPointer`, `glNormalPointer`, `glColorPointer`, `glTexCoordPointer`, `glDrawArrays`, `glDrawElements`, `glColor4f`, `glNormal3f`, `glLightfv`, `glLightModelfv`, `glMaterialfv`, `glMaterialf`, `glColorMaterial`, `glGenTextures`, `glDeleteTextures`, `glBindTexture`, `glTexImage2D`, `glTexSubImage2D`, `glTexParameteri`, `glTexEnvi`, `glBlendFunc`, `glDepthFunc`, `glDepthMask`, `glCullFace`, `glScissor`, `glClearColor`, `glClear`, `glColorMask`, `glFlush`, `glGetIntegerv` (only for `GL_MAX_TEXTURE_SIZE`) and `glGetError`.

The core keeps these rules, and a backend needs to do no more:

- Triangles come from client-side vertex arrays of floats. A vertex has a position, a normal and texture coordinates, and takes the current color from `glColor4f`.
- There are three matrices with their stacks: the modelview, the projection and the texture matrix.
- Lighting is per vertex, as GL does it. It is the light model's ambient term, at most two directional lights (`GL_LIGHT0` and `GL_LIGHT1`) with an infinite viewer, and the material's specular term. As in 1.1, the specular term is added before texturing, so a texture darkens it with the rest of the lit color. The core gives highlights only to what has no texture over it, such as checkers, tiles and dice around their marks, and draws painted boards matte. The current color is the ambient and diffuse material (`GL_COLOR_MATERIAL` with `GL_AMBIENT_AND_DIFFUSE`), and normals are kept unit length with `GL_NORMALIZE`.
- One texture unit is used, in `GL_MODULATE` or `GL_DECAL` mode, with no multitexturing. Textures are RGBA of unsigned bytes, or coverage alone (`GL_ALPHA`), and their sides are powers of two no larger than 1024 and no larger than the card says it can do. Unless Large textures is on at High, the core asks for 16 bits a texel (`GL_RGBA4` and `GL_ALPHA4` as the internal format), which OpenGL 1.1 allows. A card may keep them at 16 or 4 bits or widen them. They are filtered with `GL_LINEAR` and wrapped with `GL_CLAMP`, with no mipmaps and no packed or BGRA formats. The core paints each picture into its texture inside a one-pixel gutter that copies the picture's edge, glyphs and a die's faces included, and keeps its texture coordinates inside the gutter. So the filter never reaches `GL_CLAMP`'s border color, and nothing bleeds from one picture into the next.
- Pixels go to `glTexImage2D` and `glTexSubImage2D` in tight rows, with no padding at the end of a row. A platform that draws with a real OpenGL sets `GL_UNPACK_ALIGNMENT` to 1 once with `glPixelStorei`, since its default is 4 and a row of coverage texels is rarely a multiple of 4 bytes wide. The core never calls `glPixelStorei` itself. It also makes every row it uploads a whole number of 4-byte units, by padding the width of a string in a sheet of text, so a card left at the default alignment of 4 reads the rows right too.
- Blending is `GL_SRC_ALPHA` over `GL_ONE_MINUS_SRC_ALPHA`. There is a depth test, back-face culling and a scissor box.
- Text is quads from a glyph atlas, a texture painted once for each size and weight. At the Low detail a whole string is one rectangle from a shared sheet of text instead (see Graphics detail).
- Nothing newer than OpenGL 1.1 is used: no `glDrawRangeElements`, no 3D textures, no imaging subset, no shaders of the core's own, no framebuffer objects, no float textures and no extensions of any kind.

The core paints every texture itself, with its own painter (`core/paint.c`), so a board, a tile or a die has the same pixels on every platform. Only the glyphs come from the platform, which draws them with its own fonts.

WebGL has no fixed function, so `web/pn_gl.js` emulates 1.1's exactly, specular term included, so a browser shows what Windows XP would. It has one shader, keeps the matrix stacks in JavaScript, works out the lighting per vertex in the shader, and copies the client-side arrays into buffers for each draw. WebGL has no `GL_CLAMP`, so it uses `CLAMP_TO_EDGE`, which gives the same pixels because the core never samples past its gutters. It is the only code in the project that calls WebGL. `test/test_boundary.py` checks that it implements every call in `pn_gl.h` and keeps the rules, that `pn_gl.h` has nothing newer than OpenGL 1.1, and that the core uses nothing `pn_gl.h` doesn't declare. The native tests draw through a GL that checks each texture and matrix stack.

## Everything else: `platform.h`

- **What it has.** `pf_has(feature)` says whether the platform has a feature only some platforms have: `PF_CREDENTIALS` (a sign-in form of its own, for password managers), `PF_PUSH` (notifications while the program is closed), `PF_ROUTE` (an address for each screen), `PF_SESSION` (a session kept between runs), `PF_FULLSCREEN`, `PF_LINKS` (opening an address in a browser), `PF_FILES` (files the parlor serves beside the program, such as its color presets) and `PF_SCROLL_BY_HAND` (a pointer with no wheel, which a program with no scroll bars can hear). With `PF_SCROLL_BY_HAND` a press in a scroll area followed by a drag scrolls it, as a finger does, and the arrow keys, Page Up, Page Down, Home and End scroll the area under the pointer.
- **The surface.** `pf_size` gives its size in points and the device pixels to a point. `pf_redraw` asks for `pn_frame()` to be called soon.
- **The clock.** `pf_now_ms` and `pf_timer`, which calls `pn_timer(id)` once. On the web, `pf_now_ms` gives the time the browser stamped on a pointer event while the core handles that event, so a slow frame between the event and its handling does not make a finger that is still moving look as if it had rested.
- **The connection.** `pf_conn_open`, `pf_conn_send` (one request line), `pf_conn_close` and `pf_conn_open_now`. The platform calls `pn_conn_up`, `pn_conn_bytes` and `pn_conn_down`. A request line is printable ASCII with a TAB between its fields, at most 127 characters. A WebSocket sends it as one message with no line ending. On the parlor's native port the platform sends the opening line `PARLORNET/1` first, and then ends each line with the line ending that the opening chose. [protocol.md](protocol.md) says how the program uses the protocol.
- **Storage.** `pf_store_get` and `pf_store_set` keep small values between runs.
- **Sound.** `pf_sound` plays one of the `PF_SND_` sounds.
- **Full screen.** `pf_fullscreen` and `pf_is_fullscreen`, with `PF_FULLSCREEN`, which a platform has only where it can take the program full screen. Without it the core shows no full-screen button. A table that asked for full screen leaves it when the table closes. Full screen that the platform went to by itself, as the Mac OS 9 program does from its View menu, stays. A platform that can't, but knows how the player can get there another way, answers `pf_param("homescreen", ...)`, and the table's menu then says: "To play full screen on this device, add this page to the Home Screen." The web asks for full screen on the whole page, with the Fullscreen API and its `webkit` prefix where Safari needs it. Safari on an iPhone has no Fullscreen API for a page, so the web platform has no `PF_FULLSCREEN` there and gives that answer, and a program opened from the Home Screen has no browser bars to hide, so it has neither.
- **Typing.** With `PF_TEXT` the platform owns text entry, and the core only draws what it is told. `pf_text_begin(value, kind, max, label, x, y, w, h)` puts the platform's own text input over a rectangle in the core's points, with the field's text, the longest text it takes, a name for screen readers and what it is for (`kind`: 0 a line of text, 1 an email address, 2 a password or a code, which the core draws as dots, 3 a chat line). The core calls it while the tap that opened the field is still being handled, so a platform that gives its keyboard only to a focus made by a tap can do that. The platform owns the keyboard, the input method, selection, paste and composition. It calls `pn_text(value, caret)` as the text changes, with the text as the player sees it and the caret's place in bytes, and it sends Return as `pn_key(PN_K_ENTER, mods, 1)` and Escape as `pn_key(PN_K_ESC, mods, 1)`, where the last 1 says the key came from the input. Return commits the text and Escape cancels. `pf_text_place` moves the input when the field moves or the surface does, as when a keyboard covers part of it, and `pf_text_end` takes it away. The core never draws a native control and never composes keys itself. Without `PF_TEXT` the core takes printable keys, the editing keys and Return from `pn_key` and edits the field by them, with no selection, no paste and no composition. The web uses one real `<input>`, 16 points high at least so that a phone does not zoom the page, and follows the visual viewport so that the keyboard does not push the board off the screen. Mac OS 9 would use a TextEdit record or a dialog edit item in a window over the surface, and Windows a child EDIT control. The sign-in form below is separate for now and uses its own calls. It is meant to become a client of this one, with the password manager's fill as the only addition.
- **The pointer.** `pf_cursor` gives the pointer's shape over the surface, where the platform has one. The next section says when the core asks for each shape.
- **Screen readers.** Play is a canvas program and is not offered as accessible. The server's plain web pages are the accessible version, and a screen reader user is directed to them. The web page does this with a link before the canvas, which is the first thing the keyboard reaches and stays off the screen until it has the focus, and with the canvas's name, which ends with the sentence "The plain web pages are the accessible version." The calls below are what a platform has for a reader, and they make no claim that Play is accessible. `pf_say` speaks politely, and `pf_label` says what the surface shows. After a frame that changed them, `pf_mirror` lists the widgets a reader can reach, one line for each with its id, its kind and its name. A platform with a screen reader keeps a hidden copy of them, and calls `pn_mirror` when the reader reaches one or presses it.
- **Glyphs.** `pf_glyphs` draws the characters of one size, face and weight into a coverage image, once. The face is `PF_SANS` for the text, `PF_SERIF` for headings, or `PF_MONO` for the message of the day. `PF_MONO` must be a fixed-pitch face. The core also gives every glyph of it the advance of the 0, so a platform whose monospaced font is a little off still keeps the columns. The message of the day is a window that scrolls, with a frame of a fixed size and 73 columns of text that is never wrapped (the server sends at most 73 characters to a line). On a narrow screen the text is made smaller, down to 6 points, so that the 73 columns fit. Its scroll area is in the screen reader list as a region of text (kind `t` in `pf_mirror`) whose label is the message with its runs of spaces made single, cut at 380 characters, and it follows the focus order of the window: the area, then each address in it, then the OK button.
- **Links.** `pf_open_url` (with `PF_LINKS`) opens an address in the player's default browser. The core hides every link button and link text while `pf_has(PF_LINKS)` is no, and it clears the `classic` and `terms` addresses then. A platform that answers no `classic` or `terms` (the web answers them from its page) has the core ask the server `SERVICES` after the greeting. The line `SERVICE TERMS` is the terms page, the classic pages are at the same place without `terms.htm`, or at the `HTTP` service's port on `pf_param("host")`. A platform can give the addresses to use where the server says nothing as `classic_fallback` and `terms_fallback`. The web opens a tab. Mac OS 9 sends the browser a `GURL` Apple event through Internet Config, and it answers yes only when Internet Config names a default browser. A platform opens only `http` and `https` addresses and shows the player nothing when it cannot open one.
- **What the platform was told.** `pf_param` gives a value the platform has, such as the address of the parlor's classic pages (`classic`) and of its terms page (`terms`), whether the system asks for less motion, the step of Graphics detail a new player starts at, whether Large textures starts on, and whether Stay signed in starts checked.
- **Files from the parlor.** `pf_fetch` asks for a file the parlor serves beside the program (with `PF_FILES`), and the platform answers with `pn_fetched`.
- **The sign-in form.** `pf_cred_open`, `pf_cred_place` and `pf_cred_close` (with `PF_CREDENTIALS`), and the platform calls `pn_cred_submit` or `pn_cred_cancel`. The core opens it for signing in, for a new password and for a password the server asks for, as when the password is changed, and draws the rest of the screen around it. The form for signing in also holds the Stay signed in check box, which is field 3 of `pf_cred_place`, after the password and before the button. The core draws the box and the platform's own box lies over it. The platform tells the core about the box with `pn_cred_stay` when it changes and again just before `pn_cred_submit`, so a password manager that fills the form and sends it at once uses the box as it stands. The core keeps the box on the device as the stored value `stay`, which is `on` or `off` once the player has chosen. Until then the box is as `pf_param("stay")` says: the web build answers `on` and starts checked, and a platform that answers nothing starts unchecked, as the Mac OS 9 build does. A choice the player made, checked or cleared, comes before that start. The platform opens its box from the same value. The web page's form also carries what managers on phones look for: `autocomplete` of `username` and `current-password`, `name` attributes, `autocapitalize`, `autocorrect` and `spellcheck` turned off, `enterkeyhint` of `next` and `go`, a real submit button, and a labeled check box. The core reads the name and the password when the form is sent and never from events, so a fill that sends none of them still reaches it.
- **The address.** `pf_route_get` and `pf_route_set` (with `PF_ROUTE`), and the platform calls `pn_route`.
- **The session.** `pf_session_keep` and `pf_session_forget` (with `PF_SESSION`).
- **Notifications.** `pf_push_state`, `pf_push_on`, `pf_push_off` and `pf_push_kinds` (with `PF_PUSH`), answered through `pn_push_state` or `pn_push_error`.
- **A readout.** `pn_readout(text)` gives lines of small text that the core draws in the top right corner of every frame, on a dark panel, until the next call. An empty text takes it away. A platform uses it to show its frame rate. The web never calls it.
- **What the connection is doing.** `pn_conn_note(text)` replaces the words on the connect screen while it is up, as when the platform looks up the parlor's name or says why it could not connect. The web never calls it.
- **What the client is.** `pf_client` gives the program's and the machine's names for `IDENTIFY PROGRAM` and `IDENTIFY MACHINE`.

The platform calls the core with `pn_start`, `pn_frame`, `pn_timer`, the connection's three calls, `pn_conn_note`, `pn_readout`, `pn_pointer`, `pn_wheel`, `pn_key`, `pn_text`, `pn_resize`, `pn_visible`, `pn_route`, the sign-in form's three calls, the notifications' two calls, `pn_mirror` and `pn_fetched`.

## The pointer's shape

The core asks for one shape at a time, and a platform draws it however it likes. The web uses the CSS cursors, and Mac OS 9 draws its own pictures. The core asks for the pointing hand over anything the player presses, and a platform draws it as the pointing hand where it has one. The web does, and Mac OS 9 keeps the arrow there, as the Mac always has. The core asks for the open hand over anything the player can drag, so that a drag can be found by moving the pointer. It asks for the closed hand while something is dragged or held, and for the arrow everywhere else.

| The pointer is | Shape | `pf_cursor` | CSS cursor |
|---|---|---|---|
| Over a button, a link, a check box or a square to press | The pointing hand where the platform has one (the web), the arrow on Mac OS 9 | `PF_CUR_POINTER` | `pointer` |
| Over plain things, or over nothing | Arrow | `PF_CUR_DEFAULT` | `default` |
| Over a text field | I-beam | `PF_CUR_TEXT` | `text` |
| Over a piece or a tile the player can move, a slider, a scroll bar's thumb, a scroll area on a platform with no wheel, or a Rummy Tile table that is zoomed in and can be panned | Open hand | `PF_CUR_GRAB` | `grab` |
| Dragging any of these, or holding a piece that was picked up with a click | Closed hand | `PF_CUR_GRABBING` | `grabbing` |
| Over Cannon Fire's board on the player's turn, or aiming there | Crosshair | `PF_CUR_AIM` | `crosshair` |

When the player wins a game, the core draws confetti over the table for three seconds (`core/confetti.c`). It is up to 60 small filled rectangles that fall and tumble, drawn with `gx_fill` like a button's face, so it needs nothing from the platform and runs on every platform, Mac OS 9 included. The lowest graphics detail draws half as many. Where a piece is at any moment comes from the time since the start, so a slow machine draws fewer frames and shows the same fall. It starts when the end of the game is announced, from an `END` event that names the player's seat as the winner and that came while the table was open, so a table opened after the game ended shows none. Settings' Less motion, or `pf_param("motion")` answering `reduce`, turns it off. It takes no pointer or key.

Pieces and tiles move by clicks. The first click picks one up and the second click puts it down on a valid place, while press, drag and release works as well. A piece in hand is marked, and where the player has a mouse it follows the pointer. A click on a place where it cannot go, and the Escape key, put it back. A finger does the same with two taps.

A scroll area that is longer than its window has a scroll bar at its right edge. The bar is a thin track with a thumb, and the thumb's length and place show how much of the contents is in view and where. A drag on the thumb scrolls the area, and a press on the track beside it brings the thumb there. A scroll area has no bar while its contents fit. On a platform that answers `PF_SCROLL_BY_HAND`, a drag anywhere in the area scrolls it as well.

Every scroll area moves the way a touch screen does. While a finger, a pen or a mouse drags in an area, the contents follow it exactly. When the pointer is let go, the contents keep the speed they had over the last 100 milliseconds of the drag, and friction slows them until they stop. A pointer that rested before it was let go leaves the contents where they are. The friction takes the speed down by a factor of 0.95 for every 16.7 milliseconds, and the core works it out from the elapsed time with `v * e^(-3.07 t)`, so the contents end in the same place at 2 frames a second as at 60. The motion ends when the speed is under 0.5 points a second. A press on contents that move stops them at once and is not a click. The ends of the contents stop the motion, with no bounce.

A mouse wheel that sends a step at a time, such as 100 points, moves the area in eased steps that add up while the wheel turns. A wheel or a trackpad that sends exact distances, which means every delta under 40 points, moves the area by the delta as it comes. The arrow keys, Page Up, Page Down, Home and End ease the area to where they put it. The scroll bar's thumb and a focus that Tab moves into view put the area there at once.

The core asks for frames with `pf_redraw` only while some area moves, and it takes the time step of each frame from `pf_now_ms`. A frame never moves things by more than half a second, so a platform that draws a few frames a second still gets the same end position. A platform that is idle draws no frames. A platform does not need new calls for any of this. It gives the core `pn_pointer` for the drag, the release and the cancel, and `pn_wheel` for the wheel, as before. The Rummy Tile board's pan and zoom, the pieces of the other games and the sliders take the pointer before a scroll area does, so a drag that starts on one never flings a page.

A log that grows at its end, such as the table talk, follows its end. The log shows its newest line when it comes up and moves to each new line as it arrives. A player who scrolls up to read leaves the log where it is, and a New messages mark appears at its foot. A press on the mark takes the log to its end, and so does scrolling there. What the player says is always brought into view. A screen that draws such a log asks for this with `ui_scroll_begin_ex` and `UI_SCROLL_FOLLOW`, and tells the area about a new line with `ui_scroll_news`.

## Graphics detail

Settings has two controls for the pictures. Graphics detail has two steps, Low and High. Large textures is a switch beside it, and it works with either step. Both are stored with the other settings. The core never changes either one by itself, up or down, and never lowers the detail because a software renderer is in use. A build chooses what a new player starts with through `pf_param("detail")`, which answers `low` or `high`, and `pf_param("large")`, which answers `on`. The web build starts at High with Large textures on. The native clients (Mac OS 9, Windows and X11) start at High with Large textures off. When `pf_param` answers nothing, the core starts at High with Large textures off. A player whose computer needs something else picks it in Settings. Someone with a Bondi Blue iMac picks Low.

An earlier version had a third step named Extreme. It is gone, and a stored setting of Extreme loads as High. The meshes of Extreme (discs of 48 sides, dice of 6 bevel steps and rounded corners of up to 10 segments) are gone with it, and High keeps what it always had. The bigger textures of Extreme are now the Large textures switch at High.

A step changes what the core asks of the card. It does not change what is on the screen or how a game plays.

| | Low | High |
|---|---|---|
| Reference machine | Bondi Blue iMac G3: 233 MHz G3, ATI Rage IIc, 2 MB of video memory | A 16 MB card such as the ATI Rage 128, on a 233 MHz G3 or Pentium II. The web build starts here too |
| Frame buffer assumed | 640 by 480 at 16 bits, no depth buffer | 1024 by 768, double buffered with a depth buffer, about 9 MB of the 16 |
| Lighting | None. Each face is one flat color worked out by the core | Two lights, per vertex, as the card does it |
| Meshes | Flat faces with one chamfer step where High has rounded bevels. A disc is a prism of 20 sides, a die and a tile are boxes with chamfered edges. Only faces that turn toward the eye are sent | Rounded: a disc has 20 sides and 3 bevel steps (12 and 1 in a scene of more than 30 discs), a die 4 steps, a tile 3 |
| Rounded rectangles | Corners of 3 to 5 segments | At most 6 |
| Textures | About 1 MB for a board, at most about 1.6 MB, 16 bits. Sheets of pictures (512 by 256, at most five) and of text (512 by 512 at 4 bits, at most three) hold everything, so a screen is drawn from a few textures. A picture is at most 256 by 256 and never larger than High's. A board holds less than High does | At most about 6 MB, 16 bits, with the text atlases as 4-bit coverage |
| Budget for a frame | At most about 6,000 triangles and 100 draw calls on every screen, and about 1 million pixels filled at 640 by 480 | Backgammon at most about 20,000 triangles and 60,000 vertices, the other games about 10,000 triangles, the lobby about 300 draw calls, and a CPU cost for the vertex math under 30 ms on a 233 MHz CPU |
| Redrawing | Only the part of the screen that changed, where the platform keeps the picture | Whole frames |
| Depth buffer | Not used. Pieces are drawn from the farthest to the nearest | Used |
| Background | Flat color, with no soft light behind the screens | The soft light |

### What each step is checked against

The native tests (`test/test_app.c`) draw each game's board from a real view at each step and check the counters of `gx_stats_last()` against these numbers. At Low a board stays within 5,000 triangles and 40 draw calls, and within half of what High draws, which leaves room for the screen around it, uses no lit vertices, and holds its textures within 1 MB and within what High holds. At High a board stays within the triangles and vertices above, within 300 calls and 6 MB, and under 30 ms of vertex math. With Large textures on, the tests check that High draws exactly the same triangles, vertices and calls, that Low draws at most 16 more triangles and 6 more calls, and that Low still holds its textures within what a 2 MB card has left (see Large textures). The numbers in the tables below come from the same counters, in Chrome, with the bot.

The estimate of the CPU cost assumes about 100 cycles for a vertex that is lit and about 30 for one that is not, and counts the vertices sent. At High a Backgammon table sends 8,686 lit vertices and about 2,600 others, which is about 0.95 million cycles, or 4 ms on a 233 MHz CPU. The estimate leaves out the work of the card's driver, the pixel fill, and the cost of running the core itself, so the margin is meant to be wide.

### Textures at each step

Every texture is bilinear (`GL_LINEAR`) with `GL_CLAMP` and has no mipmaps, at every step. The internal format is `GL_RGBA4` and `GL_ALPHA4`, except at High with Large textures on, where it is `GL_RGBA` (32 bits). The sizes below are with Large textures off, and include the one-pixel gutter. A board is cut into pieces, and the sizes are those of a piece.

| Texture | Low | High |
|---|---|---|
| Painted board top (felt, wood, lines, points, numbers) | Two pieces across, each 250 by 250 in a sheet, so about 500 across, and 500 by 363 for Backgammon | The size it is shown at, at least 512 and at most 4096 across, in pieces of at most 1024 by 1024 |
| Checker and disc faces (rings, numbers) | 128 by 128 | 256 by 256 |
| Dice and cube faces, six in one picture | 256 by 128 | 512 by 256 |
| Tile faces | The first of 32, 40, 48, 64, 72 and 84 that is not smaller than the tile is drawn | The next power of two at or over 1.2 times the tile, from 32 to 512 |
| Round, ring, frame and dot shapes of a scene | 128 by 128 | 256 by 256 |
| Shadow of a piece | 128 by 128 | 128 by 128 |
| Icons | The next power of two at or over the icon's size in pixels, plus the gutter | The same |
| Soft light behind a screen | None | 256 by 256 |
| Painted top of a box | 252 by 252 | 512 by 512 |
| Glyph atlas, one for each size and weight | None. The glyphs go into the sheets of text, a string at a time, at the size of the atlas | 1024 wide, up to 1024 high, 4 bits of coverage |

The pictures at Low are twice as wide and as high as they were in version 0.5.0, apart from the tile faces, which are never smaller than the tile is drawn, and the icons and the glyphs, which did not change. A card that allows only 256 across has sheets of 256 across, and gets the pictures of version 0.5.0. Pointer shapes are not textures. The platform draws them (see The pointer's shape).

The textures held for a board at Low went from 0.25 MB to 0.75 MB for Backgammon, Reversi and Grid Words, and from 0.375 MB to 0.875 MB for Cannon Fire. At High they are 3.06 MB, 2.16 MB, 2.09 MB and 2.09 MB. A player who goes from table to table fills the sheets with the pictures of the tables left. When they are full, the next frame begins with them empty and paints what it shows again, and a board that has no room is drawn from a texture of its own for that one frame.

### Large textures

Large textures makes the pictures bigger and leaves the shapes alone. No mesh gets more triangles and nothing is lit differently.

At Low, a picture that was made half as wide and as high as High's now keeps five eighths of it, so pictures are a quarter wider and taller. A disc face goes from 128 by 128 to 160 by 160, the round and ring shapes the same, a board from about 500 across to about 625 across, and a tile face from 40 by 53 to 50 by 67 on a 640 by 480 screen. A board is cut into pieces of at most 250 across, so Backgammon is six pieces where it was four. The extra pieces are a few more rectangles, at most 16 triangles and 6 draw calls on the boards in the tests. The dice faces (256 by 128), the shadows, the icons and the sheets of text stay as they are. A card that allows only 256 across keeps the smaller pictures, and the switch changes nothing there.

At High, the pictures are held at 32 bits where they were held at 16, a die's faces are 1024 by 512 where they were 512 by 256, and the glyph atlases keep 8 bits of coverage in an RGBA texture where they kept 4. A board is painted at the size it is shown at either setting.

The web build at Low does not draw at full texture size, since its pictures are the halved ones in the table above, so the switch changes what the web build draws at Low too. The web build starts with the switch on and the Mac OS 9 build starts with it off.

The bytes of textures held, from the native tests (`test/test_app.c`, which print them), with a megabyte as 1,048,576 bytes. Low is drawn at 640 by 480 and High at 1024 by 768.

| Scene | Low, off | Low, on | High, off | High, on |
|---|---|---|---|---|
| Backgammon board | 0.75 MB | 1.25 MB | 3.06 MB | 10.81 MB |
| Reversi board | 0.75 MB | 1.00 MB | 2.16 MB | 5.06 MB |
| Grid Words board | 0.75 MB | 1.00 MB | 2.09 MB | 4.56 MB |
| Cannon Fire board | 0.88 MB | 1.13 MB | 2.09 MB | 4.56 MB |
| Rummy Tile Classic board | 0.38 MB | 0.38 MB | 0.38 MB | 2.06 MB |
| A Backgammon table drawn by the whole program | 1.13 MB | 1.38 MB | 2.35 MB | 10.32 MB |
| 54 tile faces at once | 0.50 MB | 0.75 MB | | |
| Tables in turn, the most held | 1.38 MB | 1.38 MB | | |

On a 2 MB card at Low, the frame buffer (640 by 480 at 16 bits) takes 0.59 MB and leaves 1.41 MB. With the switch on, the most the tests held at Low is 1.38 MB, which fits with about 0.04 MB to spare. The sheets can hold up to five of pictures and three of text, 1.63 MB in all, which is 0.21 MB more than the card has left. The ceiling is the same with the switch off and on, and the tests did not reach it. A player on a 2 MB card whose pictures stutter or go missing should turn the switch off.

### Redrawing only what changed

The core records a frame before it draws it. Every flat shape and every item of a scene goes into the record, and each cell of a 48 by 32 grid over the screen keeps a hash of what covers it. At Low, on a platform that says `pf_param("keep")` is `1` (the picture stays on the screen from one frame to the next), the core compares the hashes with the last frame's, takes the cells that differ, joins them into at most eight rectangles, and draws only those, each as a scissor box, skipping every shape and every piece that lies outside it. A frame in which nothing changed draws nothing. A move in a game draws the squares that were involved. The platform calls `pn_invalidate()` when what is on the screen is no longer what the core drew, for example when the window was uncovered, and the next frame is drawn whole. A change of size and a change of detail do the same. The web build keeps its picture and says `keep` unless the address has `keep=0`. A platform that cannot keep the picture leaves `keep` out and gets whole frames.

### Assumptions, and what only real hardware can settle

The step counts and the reference machines are targets worked out from the cards' specifications and from the core's own counters. These need a real machine to settle:

- Whether the Rage IIc's driver for Mac OS 9 blends, textures and scissors in hardware, and what it does when it does not. The core's Low step is meant to run with a software OpenGL as well, which is why it needs no depth buffer, no lighting and little fill, but its speed there is not measured.
- How much of the 2 MB of video memory the system and the frame buffer leave for textures. The core assumes a 640 by 480 frame buffer at 16 bits, which is about 0.6 MB, and asks for a texture budget of about 1 MB for a board and 1.6 MB at the most.
- Whether a driver keeps `GL_RGBA4` and `GL_ALPHA4` at 16 and 4 bits, or widens them. Where it widens them, the pictures of a Low board take twice the bytes, 1.5 MB instead of 0.75 MB for Backgammon.
- Whether the card's driver applies a scissor box in hardware, which decides how much a redraw of a small rectangle saves.
- The frame rate on any of the three reference machines. The tests count what is sent, and they do not time a frame.

### A slow computer

When frames take too long for several seconds while something is moving, and the setting is not Low, the program shows a window once: "This computer is drawing slowly. You can lower Graphics detail in Settings." It has a "Don't show this again" choice, which is stored with the other settings. It shows nothing at Low, never more than once in a session, and changes nothing by itself.

### Limits of the card, which are not a quality step

The core asks the card for its largest texture size (`glGetIntegerv(GL_MAX_TEXTURE_SIZE)`) once and never asks for a larger texture. Painted pictures, a die's faces, a board's pieces, the text atlases and the sheets are all made no larger than the card allows. If the card says it is out of memory for a texture (`glGetError`), that picture is made half the size and offered again, up to four times, so it is drawn smaller rather than not at all. A glyph atlas that cannot fit gives way to the next smaller size of text, which is scaled. None of this is a quality step and none of it is chosen by the player. The Graphics detail setting stays as the player left it.

## What the core costs a frame

The core counts what each frame costs. `gx_stats_last()` in `core/gfx.h` gives the draw calls, the vertices and triangles sent (a mesh counts each vertex once, and a flat shape three for each triangle), the vertices that were lit, an estimate of the pixels filled with overdraw counted, and the bytes of textures held. A rectangle or a glyph counts its own area, cut to the screen and the clip, and a mesh counts the box its corners cover on the screen, shaded at 55%. `pn_stats` gives the same numbers as one line of text. In the web build, `?stats` in the address draws that line at the bottom left, and `Module._pn_stats` reads it. Reading it without drawing it, as the measurements below do, leaves the frame as it was.

These are the numbers for the program at version 0.3.0 in Chrome, with one device pixel to a point, at 640 by 480 for Low and at 1024 by 768 for High, with Large textures off. A game is measured with the bot at the start of the game, after one move, and with the table talk open over it. Every frame is drawn whole (`keep=0` in the address), since a frame that redraws a part has fewer to count.

| Screen | Low calls | Low triangles | Low fill, million px | Low textures, MB | High calls | High triangles | High textures, MB |
|---|---|---|---|---|---|---|---|
| Sign in | 8 | 496 | 0.30 | 0.38 | 18 | 872 | 0.44 |
| Lobby | 25 | 1,080 | 0.53 | 0.38 | 109 | 3,892 | 0.67 |
| Backgammon at the start | 16 | 1,278 | 0.25 | 0.38 | 128 | 14,222 | 3.9 |
| Backgammon after a move | 16 | 1,278 | 0.25 | 0.38 | 128 | 14,214 | 4.1 |
| Backgammon with table talk | 39 | 1,770 | 0.84 | 0.38 | 156 | 15,118 | 4.1 |
| Reversi at the start | 13 | 544 | 0.18 | 0.38 | 41 | 2,444 | 3.1 |
| Reversi after a move | 13 | 592 | 0.18 | 0.38 | 50 | 3,254 | 3.1 |
| Reversi with table talk | 32 | 1,068 | 0.78 | 0.38 | 74 | 4,180 | 3.1 |
| Grid Words at the start | 20 | 730 | 0.13 | 0.38 | 50 | 2,054 | 3.0 |
| Grid Words with table talk | 37 | 1,174 | 0.72 | 0.38 | 70 | 2,838 | 3.0 |
| Cannon Fire at the start | 25 | 1,274 | 0.10 | 0.38 | 58 | 3,562 | 3.1 |
| Cannon Fire after a shot | 25 | 1,276 | 0.10 | 0.38 | 59 | 3,558 | 3.2 |
| Cannon Fire with table talk | 43 | 1,782 | 0.70 | 0.38 | 94 | 4,908 | 3.2 |
| Rummy Tile Classic at the start | 27 | 1,064 | 0.53 | 0.38 | 121 | 3,382 | 2.2 |
| Rummy Tile Classic with table talk | 42 | 1,536 | 1.13 | 0.38 | 141 | 4,268 | 2.2 |

At version 0.3.0 every screen at Low was under 1,800 triangles, 45 calls and 1.2 million pixels, and holds 0.38 MB of textures. At High Backgammon is at 15,118 triangles at most, against a budget of about 20,000, the other games at 4,908 at most, against about 10,000, the lobby at 109 calls, against about 300, and the most textures held is 4.1 MB, against about 6.

What costs the most at each step:

- **Triangles and vertices.** Backgammon, by far, at High. Every checker is a rounded disc and a die is a rounded box, and the board's frame is a mesh. At Low a disc has 20 flat sides, only the ones facing the player are sent, and the boards are about twice the triangles they were at version 0.5.0: Backgammon from 716 to 1,528, Reversi from 1,360 to 2,608, Cannon Fire from 484 to 728 and Rummy Tile Classic from 110 to 154, as the native tests draw them. The sign-in screen goes from 590 to 686 triangles and the lobby from 1,314 to 1,558, since only their rounded corners have more segments. The table above is from version 0.3.0.
- **Draw calls.** The lobby and Rummy Tile Classic at High. The core batches the flat shapes of a frame into a few calls by texture and clip, never changing the order of two shapes that overlap, so a lobby that took 681 calls in version 0.2.4 takes about 110. A tile is a mesh with its own picture, so each of Rummy Tile Classic's tiles is a call or two. At Low the tiles, discs and text share one sheet and go out in a few calls.
- **Fill.** The screens with a window open, which add the window's backdrop over the whole screen and its card. Low leaves out the soft light behind the screens, which was two screens of blending.
- **Textures.** At High the glyph atlases are 1024 wide and 256 or 512 high, one for each size and weight in use, and the boards, the tiles and the icons are painted by the core's own painter, up to 1024 by 1024. The pictures are held at 16 bits, a die's faces at 512 by 256, and the atlases as 4-bit coverage. With Large textures on, the pictures and the atlases take 32 bits and a die's faces are 1024 by 512, which is where the megabytes go (see Large textures). At Low everything sits in the sheets, which are 0.25 MB each for pictures and 0.125 MB each for text.

## Textures and the oldest graphics cards

The largest texture the core makes is 1024 by 1024, a painted board or, with Large textures on at High, a die's faces at 1024 by 512, and the glyph atlases are 1024 wide, up to 1024 high. The drawing contract allows sides up to 1024, and the core asks the card for its largest (see Limits of the card, above), so a card that allows only 256 or 512 gets pictures made at that size, and a text atlas that does not fit gives way to a smaller size of text. A card limited to 256 by 256, such as a 3dfx Voodoo, would still get a board that is soft and a lobby whose text has fewer sizes. A card with no texture hardware would need the text and the boards drawn by the platform's software rasterizer into the frame, which the core does not do.

## C89

The portable core and the renderer (`core/`) are C89, for the compilers of the systems of 25 to 30 years ago: Sun's cc, SGI's MIPSpro, HP's cc, IBM's xlc, DEC's cc for Alpha, Visual C++ 6, Watcom for OS/2 and BeOS's gcc. CI compiles every file of `core/` with `-std=c89 -pedantic -Wall -Wextra -Werror` and also with `-Wdeclaration-after-statement`, `-Woverlength-strings` and `-Wvla`, with gcc and clang, and a test does the same. The core uses no `//` comments, no `long long`, no `stdint.h`, no `inline`, no variable-length arrays, no designated initializers and no compound literals, no `snprintf` (it has its own `s_fmt`), no C99 math (`roundf`, `fminf` and the like), and no string literal over 509 characters. It uses `long` for numbers that may pass 16 bits and assumes 32-bit `int`. The platform layers (`web/`, `macos9/`, `windows/`, `x11/`) use what their own toolchains need, and the stubs are built as C99 with the core's tests.
