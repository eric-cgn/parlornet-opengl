# The platform interface

The core (`core/`) runs on any platform that fills in two headers. `core/pn_gl.h` lists the OpenGL 1.2.1 calls the core draws with, and `core/platform.h` lists everything else. The core calls nothing else of a platform's, and a platform reaches the core only through the `pn_` entry points at the end of `platform.h`. The web platform (`web/`) fills them in for browsers. A Mac OS 9 platform (`macos9/`) would fill them in with Apple's OpenGL, Open Transport and the Toolbox.

## Drawing: OpenGL 1.2.1's fixed function

Everything the core draws is something OpenGL 1.2.1's fixed function can draw, as Apple shipped it for Mac OS 9. The core uses these calls, with GL's own names and arguments: `glMatrixMode`, `glLoadIdentity`, `glLoadMatrixf`, `glMultMatrixf`, `glPushMatrix`, `glPopMatrix`, `glTranslatef`, `glScalef`, `glRotatef`, `glOrtho`, `glFrustum`, `glViewport`, `glEnable`, `glDisable`, `glEnableClientState`, `glDisableClientState`, `glVertexPointer`, `glNormalPointer`, `glColorPointer`, `glTexCoordPointer`, `glDrawArrays`, `glDrawElements`, `glColor4f`, `glNormal3f`, `glLightfv`, `glLightModelfv`, `glLightModeli`, `glMaterialfv`, `glMaterialf`, `glColorMaterial`, `glGenTextures`, `glDeleteTextures`, `glBindTexture`, `glTexImage2D`, `glTexSubImage2D`, `glTexParameteri`, `glTexEnvi`, `glBlendFunc`, `glDepthFunc`, `glDepthMask`, `glCullFace`, `glScissor`, `glClearColor`, `glClear`, `glColorMask` and `glFlush`.

The core keeps these rules, and a backend needs to do no more:

- Triangles come from client-side vertex arrays of floats. A vertex has a position, a normal and texture coordinates, and takes the current color from `glColor4f`.
- There are three matrices with their stacks: the modelview, the projection and the texture matrix.
- Lighting is per vertex, as GL does it. It is the light model's ambient term, at most two directional lights (`GL_LIGHT0` and `GL_LIGHT1`) and the material's specular term. The specular term is added after texturing, as `GL_SEPARATE_SPECULAR_COLOR` sets it. The current color is the ambient and diffuse material (`GL_COLOR_MATERIAL` with `GL_AMBIENT_AND_DIFFUSE`).
- One texture unit is used, in `GL_MODULATE` or `GL_DECAL` mode. Textures are RGBA with 8 bits a channel, and their sides are powers of two no larger than 1024. They are filtered with `GL_LINEAR` and clamped with `GL_CLAMP_TO_EDGE`, with no mipmaps.
- Blending is `GL_SRC_ALPHA` over `GL_ONE_MINUS_SRC_ALPHA`. There is a depth test, back-face culling and a scissor box.
- Text is quads from a glyph atlas, a texture painted once for each size and weight.
- There are no shaders of the core's own, no framebuffer objects, no float textures, no instancing and no extensions.

The core paints every texture itself, with its own painter (`core/paint.c`), so a board, a tile or a die has the same pixels on every platform. Only the glyphs come from the platform, which draws them with its own fonts.

WebGL has no fixed function, so `web/pn_gl.js` emulates it. It has one shader, keeps the matrix stacks in JavaScript, works out the lighting per vertex in the shader, and copies the client-side arrays into buffers for each draw. It is the only code in the project that calls WebGL. `test/test_boundary.py` checks that it implements every call in `pn_gl.h` and keeps the rules, and the native tests draw through a GL that checks each texture and matrix stack.

## Everything else: `platform.h`

- **What it has.** `pf_has(feature)` says whether the platform has a feature only some platforms have: `PF_CREDENTIALS` (a sign-in form of its own, for password managers), `PF_PUSH` (notifications while the program is closed), `PF_ROUTE` (an address for each screen), `PF_SESSION` (a session kept between runs), `PF_FULLSCREEN` and `PF_LINKS` (opening an address in a browser).
- **The surface.** `pf_size` gives its size in points and the device pixels to a point. `pf_redraw` asks for `pn_frame()` to be called soon.
- **The clock.** `pf_now_ms` and `pf_timer`, which calls `pn_timer(id)` once.
- **The connection.** `pf_conn_open`, `pf_conn_send` (one request line), `pf_conn_close` and `pf_conn_open_now`. The platform calls `pn_conn_up`, `pn_conn_bytes` and `pn_conn_down`.
- **Storage.** `pf_store_get` and `pf_store_set` keep small values between runs.
- **Sound.** `pf_sound` plays one of the `PF_SND_` sounds.
- **Full screen.** `pf_fullscreen` and `pf_is_fullscreen`.
- **Typing.** `pf_text_begin`, `pf_text_place` and `pf_text_end` give a text field the core draws its keys and its input method, and the platform calls `pn_text` as the text changes.
- **Screen readers.** `pf_say` speaks politely, and `pf_label` says what the surface shows.
- **Glyphs.** `pf_glyphs` draws the characters of one size and weight into a coverage image, once.
- **Links.** `pf_open_url` (with `PF_LINKS`).
- **The sign-in form.** `pf_cred_open`, `pf_cred_place` and `pf_cred_close` (with `PF_CREDENTIALS`), and the platform calls `pn_cred_submit` or `pn_cred_cancel`.
- **The address.** `pf_route_get` and `pf_route_set` (with `PF_ROUTE`), and the platform calls `pn_route`.
- **The session.** `pf_session_keep` and `pf_session_forget` (with `PF_SESSION`).
- **Notifications.** `pf_push_state`, `pf_push_on`, `pf_push_off` and `pf_push_kinds` (with `PF_PUSH`), answered through `pn_push_state` or `pn_push_error`.
- **What the client is.** `pf_client` gives the program's and the machine's names for `CLI PROG` and `CLI MACH`.

The platform calls the core with `pn_start`, `pn_frame`, `pn_timer`, the connection's three calls, `pn_pointer`, `pn_wheel`, `pn_key`, `pn_text`, `pn_resize`, `pn_visible`, `pn_route`, the sign-in form's two calls and the notifications' two calls.
