# Build notes

The first automated job in this repository only cross-compiles the hardware probe. It does not pretend to build Far Cry 3.

The game build has a host/target split:
- host: x86_64 ReXGlue code generator, consuming the user's own XEX;
- target: Linux AArch64 runtime and generated game code, linked against the target ArkOS sysroot and graphics/audio/input libraries.

Do not run an AArch64 generator executable on an x86_64 CI runner. Do not try to generate game code in a public workflow without an explicit, private, user-controlled way to provide the game files.
