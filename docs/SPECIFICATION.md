# Specification

What glbsketch does and what must not break. It describes the code as it is; what is planned is in [TODO.md](TODO.md).

## What it is

A static C++20 library, namespace `glbsketch`. A program hands it a scene file it holds in memory and asks about the scene.

**The library guarantees:** a file is read, or refused with a reason; no other file, no window, no network is ever touched; nothing is
kept between calls; the same input gives the same answer.

**The program owns:** where scenes are kept, what is done with an answer, and every word about comics, pages and panels: the
library knows none of them.

## Axes and units

Metres. **Z is up**, x and y lie along the floor. A GLB has y up: its (x, y, z) is (x, −z, y) here.

## A scene

`Scene::read()` takes the bytes of a GLB 2.0 file. A `Scene` never changes, is cheap to copy, and may be used from several threads at
once.

- **Taken:** the triangles (lists, strips and fans) of the file's default scene, or its first, where the nodes put them, with their
  normals; a surface with none is flat. Triangles with no size are left out. Numbers may be packed (`KHR_mesh_quantization`).
- **Not taken:** materials, textures, cameras, lights, animations, morph targets. A mesh with a skin stands as it was modelled.
- **Refused** as `Unsupported`: a file that requires an extension not known here (Draco and meshopt compression among them), keeps
  its data in another file, or has sparse accessors.

### Objects

An object is a node at the top of the scene with all that hangs on it; one with nothing to draw is left out. A single node that holds
all the others and has no mesh of its own is the exporter's wrapping: the nodes in it are the objects, wherever it puts them. A single node round a single
mesh is an object with that node's name.

### Names and versions

`door@open` is the object `door` in its version `open`; spaces round either are dropped. Objects of one name are versions of one
thing, of which a picture shows one; `door` beside `door@open` is a version too, the one with no name.

Two objects never have both the same name and the same version, as a program refers to them by these words:

| In the file | Read as |
|---|---|
| no name | `object 3`, by its place |
| `chair`, `chair` | `chair`, `chair (2)`: two chairs, both drawn |
| `Mara@sits`, `Mara@sits` | `Mara@sits`, `Mara@sits (2)` |

## A file is not trusted

A scene comes from an assistant, a shop or a stranger. Whatever the bytes are, `Scene::read()` returns a scene or throws `SceneError`:

| Reason | When |
|---|---|
| `NotGlb` | it is no GLB 2.0 |
| `Damaged` | it contradicts itself: data past its end, a corner that is not there, nodes that form no tree, a point that is no number |
| `Unsupported` | see above |
| `TooLarge` | it is past the `Limits` |
| `Empty` | there is nothing to draw |

- **`Limits`** bound the file's bytes (256 MiB), the triangles (2 000 000) and the meshes' pieces (100 000), counted as often as they are
  used: a small file can use one mesh a million times. They are checked before memory is taken for what they count.
- **Every place read from** is checked to lie within the file and on an address fit for its numbers, in a way no large number can
  overflow. cgltf's own check, `cgltf_validate()`, does not do this and is not relied on.
- Nothing walks the nodes by recursion, so no depth of them can exhaust the stack.

`SceneError::what()` is a sentence for the person who chose the file.

## Third-party code

Downloaded when the library is configured, at a fixed version checked by its hash (`CMakeLists.txt`).

| | Version | Licence | For |
|---|---|---|---|
| [cgltf](https://github.com/jkuhlmann/cgltf) | 1.15 | MIT | reading the GLB container and its JSON |
