# ParlorNet Play in OpenGL

parlornet-opengl is ParlorNet Play written once in C. One core holds the protocol, the screens, the widgets, the chat and each game's drawing and input. It draws with the fixed-function calls of OpenGL 1.2.1, and it reaches everything else through a small platform layer. For today's browsers and phones, Emscripten compiles it to WebAssembly over WebGL. A native Mac OS 9 build is planned on the same core.

It plays at any ParlorNet parlor. The server is [eric-cgn/parlornet](https://github.com/eric-cgn/parlornet), and its protocol is described in docs/protocol.md there.

This repository is new, and the work is in progress on the dev branch.
