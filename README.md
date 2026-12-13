# ParlorNet Play in OpenGL

parlornet-opengl is ParlorNet Play written once in C. One core holds the protocol, the screens, the widgets, the chat and each game's drawing and input. It draws with OpenGL 1.1's core, and it reaches everything else through a small platform layer. For today's browsers and phones, Emscripten compiles it to WebAssembly, and a layer of JavaScript fills in the platform with WebGL, a WebSocket and the browser's own fonts. A native program for Mac OS 9 runs the same core with Apple's OpenGL, Open Transport and the Toolbox. The core is C89 so that the compilers of older systems can build it.

It plays at any ParlorNet parlor. The server is [eric-cgn/parlornet](https://github.com/eric-cgn/parlornet), and its protocol is described in docs/protocol.md there. A ParlorNet server serves this program at `/play/`, and the program talks to the server's Play extension over a WebSocket. Every line it sends and reads is fields separated by a TAB, as docs/protocol.md there describes. [docs/protocol.md](docs/protocol.md) here says how the program uses it.

Play draws on a canvas and is not offered as accessible. The server's plain web pages are the accessible version, and they are the default basic interface. The first thing the keyboard reaches, and the first thing a screen reader hears, is a link to them, hidden until it takes the keyboard focus. The canvas's name says the same thing. The page for browsers without WebGL has the link too. While the site has a terms and privacy page, the sign-in screen and Settings link it.

It signs in, with Stay signed in, and has the lobby, the activity, the leaderboard, profiles, the message of the day and Settings, with notifications on the web. At a table the board takes the screen, with the players, the game's actions and a chat window around it, and the layout follows the screen as it turns.

Five games have boards here: Backgammon, Reversi, Grid Words, Cannon Fire and Rummy Tile Classic. The parlor's other games are marked Coming soon. Their tables are listed, but they are played on the classic web pages, by telnet or with their own programs.

When the player wins a game, confetti falls over the table for three seconds. Less motion in Settings, and the browser's own reduced motion setting, turn it off.

## The layout

- `core/` is the portable core, in C99 with no compiler extensions and little of the C library. `app.c` is the program around the games, `table.c` a table, and each `g_` file one game's board, behind the interface in `game.h`. It includes nothing from outside its own folder, so another project can take it as it is. `core/platform.h` is the whole platform interface, and `core/pn_gl.h` lists the OpenGL 1.1 calls the core uses.
- `web/` is the platform for browsers: `pn_gl.js` fills in the OpenGL calls with WebGL, `pn_web.js` fills in the rest, `main.c` starts the program, and `index.html` and `play.css` are the page around the canvas. `sw.js` is the service worker that shows notifications, and `manifest.webmanifest` and `icon.svg` are for the Home Screen.
- `macos9/` is the platform for Mac OS 9 on PowerPC, a native program built with Retro68. Its README says what it does.
- `windows/` and `x11/` hold the Windows and X11 platforms. Each is a stub that compiles and links with the core on every build, and its README lists what a platform must fill in.
- `test/` holds the core's own tests, built natively, the boundary checks and the tests of the web build in headless Chrome.
- `docs/platform.md` describes the platform interface and the drawing contract. `docs/protocol.md` describes how the core reads and sends the protocol.

## Building

You need Docker and Python 3. Run:

```
tools/build.sh
```

It compiles the core and the web platform with Emscripten, from its official image pinned by digest, into `build/web`, with the page, the service worker, the manifest and the icons beside it. `tools/icons.py` draws the PNG icons. `EMSDK_IMAGE` names another image to use instead. Nothing built is kept in the repository.

`macos9/build.sh` builds the Mac OS 9 program with Retro68's GCC for PowerPC, from the Retro68 image that the project's other classic Mac programs use, pinned by digest. It leaves a MacBinary, a BinHex file and an 800K disk image in `build/macos9/release`.

To try the build at a parlor of your own, run `python3 tools/serve.py --parlor HOST:PORT`, giving the address of the parlor's Play extension, and open http://127.0.0.1:8000/play/. It serves the build and passes the rest of `/play/` to the parlor, the WebSocket included.

The tests are run with `python3 -m unittest discover test`. They build the core natively with the system's C compiler, so they need one. The tests of the web build need the build and Chrome or Chromium; `CHROME` names the browser's program if it isn't found. One test opens a table of each game in headless Chrome at the sizes of three phones, upright and on their sides, and of seven windows of a desktop or of Mac OS 9, from 640 by 480 to 1920 by 1080. It checks that the board fills its room, that at a desktop size it reaches most of the screen's width or height, that nothing leaves the screen or lies over anything else and that the buttons are big enough to press. Setting `LAYOUT_SHOTS` to a folder makes it keep a screenshot of each table. One more test plays a whole game of Reversi against the bot in the browser, with a real server. It runs when `PARLORNET_SERVER` names a checkout of the server ([eric-cgn/parlornet](https://github.com/eric-cgn/parlornet)) and Python is 3.13 or later, and it is skipped otherwise. A test of the sign-in screen opens it at the sizes of phones, with and without a keyboard, and checks the Stay signed in box and how a password manager's fill reaches it. With the same server it also checks that the sign-in key is saved only when the box was ticked. `SIGNIN_SHOTS` names a folder that keeps a screenshot of each size.

## Versions and releases

The version is in `VERSION`. Changes go into `dev` by pull request, squashed, and `main` takes only merges from `dev`, which is how a release is made. Every pull request and every push to `main` builds and runs the tests (`.github/workflows/ci.yml`). A pull request into `main` fails unless it comes from `dev`. Every push to `dev` publishes a `dev` pre-release that replaces the last one (`.github/workflows/dev.yml`).

A push to `main` whose version has no release yet runs the release (`.github/workflows/release.yml`). It builds, runs the tests, tags the commit `v<version>` and publishes a GitHub Release with the files a parlor serves at `/play/` (`play.wasm`, `play.js`, `index.html`, `play.css`, `sw.js`, `manifest.webmanifest` and the icons), and the Mac OS 9 program as `parlornet-play-macos9.bin`, `.hqx` and `.dsk`, with the SHA-256 sums of every file in `SHA256SUMS`. `tools/release.py` gathers the web files from `build/web` into `build/release`, and the release adds the Mac OS 9 files from `build/macos9/release`.

## License

MIT. See LICENSE.

The MIT License covers ParlorNet Play's code. It doesn't cover the name ParlorNet Play, its icons or its branding, and OneInAMillion Software keeps all rights to those. If you fork ParlorNet Play, give it a new name and icon. You can (and are encouraged to) say it's based on ParlorNet Play.
