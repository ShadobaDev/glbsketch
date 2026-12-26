# glbsketch — notes for coding agents

A C++20 static library that draws a 3D scene from a camera as a sketch: lines, shadow and a perspective grid. It is built from
its sources by the program that uses it. Default branch: `main`.

How to contribute — what a change must include, commit messages, the CHANGELOG — is in
[CONTRIBUTING.md](CONTRIBUTING.md). Read it before proposing a commit message or a CHANGELOG entry.

## Always
- A scene file is somebody else's: nothing in it is believed before it is checked (`docs/SPECIFICATION.md`, *A file is not trusted*).
- The library opens no file and no window, keeps no state between calls, and knows nothing of comics, panels or pages.
- The same scene and the same camera give the same picture.
- No dependency besides the C++ standard library and cgltf, which CMake downloads.

## Where to look

| When you… | Read (`docs/`) |
|---|---|
| need the contract: what it does, what must not break | `SPECIFICATION.md` |
| write code | `CODING_STYLE_CPP.md` |
| plan work by its semver impact | `TODO.md` |
| build, test | `CHEATSHEET.md` |
| prepare a release | `GITHUB-RELEASE.md` |
| hit a known past bug | `ISSUES.md` |

## Build and test

Presets `msvc`, `mingw`, `linux-gcc`, `linux-asan` and `linux-coverage`; the commands are in `docs/CHEATSHEET.md`. A change of the reader is
tested with `linux-asan` too: only the sanitizers see a read past the file.
