# Build and test

One preset per toolchain; the same name works for all three commands.

| Preset | Host | Toolchain |
|---|---|---|
| `msvc` | Windows | Visual Studio 2022 (Build Tools are enough) |
| `mingw` | Windows | MSYS2 GCC + Ninja on PATH: `C:\msys64\ucrt64\bin` or `C:\msys64\mingw64\bin` |
| `linux-gcc` | Linux / WSL | GCC + Ninja |
| `linux-asan` | Linux / WSL | GCC + AddressSanitizer and UBSan: the one that sees a read past the file |
| `linux-coverage` | Linux / WSL | GCC + gcov: what the tests run of the library |

```bash
cmake --preset mingw
cmake --build --preset mingw
ctest --preset mingw
```

The first configuration downloads cgltf, and GoogleTest unless the system has it. Built as part of another project, only the library is built;
`-DGLBSKETCH_TESTS=ON` adds the tests, `-DGLBSKETCH_TOOL=ON` the tool.

## Coverage, as CI measures it

gcovr comes from pipx: a distribution's own can be too old. CI fails below 100 % of the lines or 90 % of the branches, and sends
the report to Coveralls.

```bash
sudo apt install pipx && pipx install gcovr   # once
cmake --preset linux-coverage && cmake --build --preset linux-coverage && ctest --preset linux-coverage
gcovr --root . --filter src/ --filter include/ --exclude-throw-branches --exclude-unreachable-branches \
      --exclude-noncode-lines --txt-summary --fail-under-line 100 --fail-under-branch 90 build/linux-coverage
```

Coverage adds up across runs: delete `build/linux-coverage` for a clean report.

## The command-line tool

For looking at a scene without a program of one's own. `glbsketch --help` tells the rest.

```bash
build/mingw/glbsketch kitchen.glb                                    # what is in it
build/mingw/glbsketch kitchen.glb eye.png                            # somebody in it, at eye level
build/mingw/glbsketch kitchen.glb low.png --start low --size 1000x1600 --show door@open --hide "front wall"
build/mingw/glbsketch kitchen.glb wide.png --lens panorama --width 150 --at 2.1,0.5,1.45 --yaw 28
```

With `msvc` it is in `build/msvc/RelWithDebInfo/`.
