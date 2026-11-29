# Contributing to ParlorNet Play in OpenGL

Contributions are welcome: a fix, a test, a game's drawing or a platform of your own. Pull requests go to the `dev` branch, where each one is tested and squashed into a single commit. `main` takes only merges from `dev`, which is how a release is made, and a pull request into `main` from any other branch fails its check.

## The rules of the core

- The core is C99 with no compiler extensions, and it must build with Emscripten, Retro68's GCC for Mac OS 9 and a compiler for Windows. The tests build it with `-std=c99 -pedantic -Wall -Wextra -Werror`.
- The core includes only its own headers and a few of the C library's (`math.h`, `stdlib.h`, `string.h` and `stdarg.h`). It never prints, opens files or reads the clock itself. It asks the platform through `core/platform.h`.
- The core draws only with the OpenGL 1.1 calls in `core/pn_gl.h`, within the drawing contract in `docs/platform.md`. A test fails if the web platform's GL does more, or if a texture breaks the rules.
- A feature only one platform has goes behind `pf_has()`, and the core leaves it out where the platform lacks it.

## Names, trademarks and other people's software

ParlorNet uses names of its own for its games and draws them in its own way. Please do the same: describe a game in your own words, use ParlorNet's names for it, and don't copy a commercial product's names, artwork or look. Nothing third-party is used or loaded by the program, whether libraries, fonts or files from another site. Code under an open-source license may be read for facts about a protocol, but this project's code is its own, under its MIT license.
