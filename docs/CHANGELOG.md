# Changelog

Changes between releases, for users of glbsketch. Versioning follows the pre-1.0 rules in
[TODO.md](TODO.md): breaking changes bump the MINOR, additions and fixes the PATCH.

## [0.2.2] — 2027-01-01

Nothing changes for a program that uses glbsketch: this release is for the tools glbsketch is developed with.

## [0.2.1] — 2027-01-01

### Changed

- **While the camera moves, a large scene is drawn many times faster,** and `seenAt()` answers at once: what is hidden and shown is gone through only when it changes.
- **A large scene is read two to three times faster,** by all the computer's threads but two, and takes less memory.
- **A scene past the limits is told with numbers:** how many triangles it has, or how large the file is, and the limit.

## [0.2.0] — 2026-12-31

### Added

- **Ambient occlusion** (`DrawOptions::occlusion`, `Drawing::occlusion`): how shut in each place is, whatever the lights do. Off until asked for.

### Changed

- **Breaking: light comes from the sun and from the things named as shining** (`Light::sources`), as many as wanted, each throwing its own shadow. `Light::lamp` and `Light::lampAt` are gone:
  name the lamp's object instead. A light no longer hangs under the ceiling, nor under an object for being named `lamp`.
- **Where no light reaches, nothing is in shadow,** and `Drawing::lit` says so. It was dark all over.

### Fixed

- **The shadow on a round thing of few triangles no longer ends in steps.**

## [0.1.3] — 2026-12-31

### Added

- **What goes through what, and what hangs in the air** (`check()`): how far one has to be moved to come free and where they meet, and how far what hangs is from the nearest thing.

## [0.1.2] — 2026-12-30

### Added

- **Things told from the rest of the picture** (`DrawOptions::subjects`): whose surface and whose line is on each pixel, to colour, fill or cut them out.
- **What a file says of a thing** (`Object::extras`), read and written: `withExtras()` changes it on one node (`Object::node`) and leaves all else in the file as it is.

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
