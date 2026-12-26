# glbsketch

[![CI](https://github.com/ShadobaDev/glbsketch/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/ShadobaDev/glbsketch/actions/workflows/ci.yml)
[![Coverage](https://coveralls.io/repos/github/ShadobaDev/glbsketch/badge.svg?branch=main)](https://coveralls.io/github/ShadobaDev/glbsketch?branch=main)
[![License: MIT](https://img.shields.io/github/license/ShadobaDev/glbsketch)](LICENSE.MIT)

> A small C++20 library that draws a 3D scene from a camera as a sketch: lines, shadow and a perspective grid.

Give it a scene (a GLB file) and where the camera stands, and it answers one question: *what does this look like from here?* The
answer is a guide to draw over, not a rendering to admire. It uses no graphics card and no window system.

It is written for [Platemaker](https://github.com/ShadobaDev/Platemaker-qt), where an artist places 3D scenes in the panels
of a comic before drawing it.

## Status

**In development, nothing released yet.** It reads and draws scenes; its lines are being tidied. What is left is in
[docs/TODO.md](docs/TODO.md).

## Example

```cpp
#include <glbsketch/drawing.hpp>

try {
    const auto scene = glbsketch::Scene::read(bytes);   // the file, held in memory

    // Somebody in it at eye level; then a step to the right, looking down a little, the door open.
    glbsketch::Shot shot = glbsketch::startingShot(scene, glbsketch::Start::EyeLevel, 16 / 9.f);
    shot.camera   = glbsketch::turned(glbsketch::walked(shot.camera, 0, 0.5f, 0), 0, -5);
    shot.versions = {{"door", "open"}};

    const auto drawing = glbsketch::draw(scene, shot, {.width = 1600, .height = 900});
    // drawing->ink, ->shade: how much of each is on every pixel, 0 to 255. Paint them as you like.
} catch (const glbsketch::SceneError& e) {
    std::cout << e.what() << '\n';                      // a sentence for the person who chose the file
}
```

## Adding it to a project

It is built with your program, from its sources; it needs CMake 3.25 and a C++20 compiler (MSVC 2022, GCC 13).

```cmake
include(FetchContent)
FetchContent_Declare(glbsketch
    GIT_REPOSITORY https://github.com/ShadobaDev/glbsketch.git
    GIT_TAG        <a release>)
FetchContent_MakeAvailable(glbsketch)
target_link_libraries(my_program PRIVATE glbsketch::glbsketch)
```

## Making a scene for it

Any program that exports GLB 2.0 will do. Two habits help:

- **One object, one node at the top, with a name:** `table`, `left wall`. Walls apart from one another, so that one can be left out.
- **Versions after an `@`:** `door@shut` and `door@open` are one door, of which a picture shows one.

## Documentation

| | |
|---|---|
| [SPECIFICATION](docs/SPECIFICATION.md) | what it does and guarantees |
| [CHEATSHEET](docs/CHEATSHEET.md) | building and testing it |
| [CHANGELOG](docs/CHANGELOG.md), [TODO](docs/TODO.md) | what changed, what is planned |
| [CODING_STYLE_CPP](docs/CODING_STYLE_CPP.md) | how its code is written |

## Licence

[MIT](LICENSE.MIT). Built into it is [cgltf](https://github.com/jkuhlmann/cgltf) by Johannes Kuhlmann, downloaded by CMake and also under the
MIT licence ([its text](https://github.com/jkuhlmann/cgltf/blob/v1.15/LICENSE)): a program that ships glbsketch ships both notices.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Security problems: [SECURITY.md](SECURITY.md).
