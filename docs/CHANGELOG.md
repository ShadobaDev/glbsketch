# Changelog

Changes between releases, for users of glbsketch. Versioning follows the pre-1.0 rules in
[TODO.md](TODO.md): breaking changes bump the MINOR, additions and fixes the PATCH.

## [0.1.2]

### Added

- **Things told from the rest of the picture** (`DrawOptions::subjects`): whose surface and whose line is on each pixel, to colour, fill or cut them out.
- **What a file says of a thing** (`Object::extras`), and which of its nodes the thing is (`Object::node`).

## [0.1.1] — 2026-12-26

### Added

- **The perspective grid's squares may be of any size** (`DrawOptions::gridEvery`); half a metre, as before, until it is set.

## [0.1.0] — 2026-12-26

### Added

- **A scene read from a GLB 2.0 file:** its objects with their names, versions (`door@open`) and sizes.
- **A scene drawn from a camera** with a straight, panorama or fisheye lens: its lines, its shadow and a perspective grid, each
  apart, to be coloured by the program. A drawing can be stopped halfway.
- **What is at a point of the picture**, shots to begin from, and a camera's steps and turns.
- **A command-line tool** that draws a scene into a PNG.
