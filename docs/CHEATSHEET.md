# Build and test

One preset per toolchain; the same name works for all three commands.

| Preset | Host | Toolchain |
|---|---|---|
| `msvc` | Windows | Visual Studio 2022 (Build Tools are enough) |
| `mingw` | Windows | MSYS2 GCC + Ninja on PATH: `C:\msys64\ucrt64\bin` or `C:\msys64\mingw64\bin` |
| `linux-gcc` | Linux / WSL | GCC + Ninja |
| `linux-asan` | Linux / WSL | GCC + AddressSanitizer and UBSan: the one that sees a read past the file |

```bash
cmake --preset mingw
cmake --build --preset mingw
ctest --preset mingw
```

The first configuration downloads cgltf, and GoogleTest unless the system has it. Built as part of another project, only the library is built;
`-DGLBSKETCH_TESTS=ON` adds the tests.
