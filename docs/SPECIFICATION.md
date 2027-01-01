# Specification

What glbsketch does and what must not break. It describes the code as it is; what is planned is in [TODO.md](TODO.md).

## What it is

A static C++20 library, namespace `glbsketch`. A program hands it a scene file it holds in memory and asks for its picture from a camera.

**The library guarantees:** a file is read, or refused with a reason; no other file, no window, no network is ever touched; nothing is
kept between calls; the same input gives the same answer.

**The program owns:** where scenes and shots are kept, the window, the mouse and keys and how fast one walks, the colours, and every
word about comics, pages and panels: the library knows none of them.

## Axes and units

Metres. **Z is up**, x and y lie along the floor. A GLB has y up: its (x, y, z) is (x, −z, y) here.

## A scene

`Scene::read()` takes the bytes of a GLB 2.0 file, and reads a large one with all the computer's threads but two. A `Scene` never changes, is cheap to copy, and may be used from several threads at
once.

- **Taken:** the triangles (lists, strips and fans) of the file's default scene, or its first, where the nodes put them, with their
  normals; a surface with none is flat. Triangles with no size are left out. Numbers may be packed (`KHR_mesh_quantization`).
- **Not taken:** materials, textures, cameras, lights, animations, morph targets. A mesh with a skin stands as it was modelled.
- **Refused** as `Unsupported`: a file that requires an extension not known here (Draco and meshopt compression among them), keeps
  its data in another file, or has sparse accessors.

### Objects

An object is a node at the top of the scene with all that hangs on it; one with nothing to draw is left out (a camera, a mesh of lines). A single node that holds
all the others and has no mesh of its own is the exporter's wrapping: the nodes in it are the objects, wherever it puts them. A single node round a single
mesh is an object with that node's name.

### Names and versions

`door@open` is the object `door` in its version `open`; spaces round either are dropped. Names are always UTF-8: what is no character in the file becomes U+FFFD. Objects of one name are versions of one
thing, of which a picture shows one; `door` beside `door@open` is a version too, the one with no name.

Two objects never have both the same name and the same version, as a program refers to them by these words:

| In the file | Read as |
|---|---|
| no name | `object 3`, by its place |
| `chair`, `chair` | `chair`, `chair (2)`: two chairs, both drawn |
| `Mara@sits`, `Mara@sits` | `Mara@sits`, `Mara@sits (2)` |

### What a file says of a thing

A node may keep data of its maker's own (`extras` in glTF). `Object::extras` hands it on as the JSON the file has, neither read nor checked, and
`Object::node` tells which of the file's nodes it is. What it means is the program's.

`withExtras()` gives the file with other extras on one node. It takes bytes and gives bytes: writing the file, and keeping what is to stay of the old
extras, are the program's. Nothing else in the file changes, whether it is known here or not. The same goes for a damaged file as in *A file is not trusted*,
as far as it is looked at: up to that node.

## A shot

A `Shot` is all that decides a picture of a scene but its size: the camera, the light, which version of each thing is shown and what is
hidden. It is plain numbers and names, for the program to keep. **Objects are named in it, never numbered**: a scene exported again,
its objects in another order, is still shown right. A name the scene does not have is passed over; `missingNames()` tells them.

- **Shown** is one version of each thing: the one said, or the scene's first.
- **Left out** is what is hidden, and **an object the camera stands in**: inside its closed material, as in a table top. Standing in a room
  is not standing in its walls, even when they are one object. What is left out throws no shadow.
- **`startingShot()`** gives a shot to begin from: the whole scene from outside, its front wall hidden, or a subject at eye level, from below, from above, close.
  The subject is the object asked for, else the first the size of a person, else what is in the middle. The camera is put on a side it is seen from.

### The camera

It stands at a point, with its yaw (0 looks along y, more is to the right), pitch (more is up) and roll, in degrees. `width` is what it takes in along
the picture's longer side, so a tall picture is not a narrow one.

| Lens | Lays the world | Vanishing points |
|---|---|---|
| `Straight` | flat; with `keepVerticals`, walls stay upright and the picture is moved instead | 1, 2 or 3, by where it looks |
| `Panorama` | round a cylinder, bent along the longer side | 4 |
| `Fisheye` | round a ball, equal areas equal; `width` is across its diagonal | 5 |

`walked()`, `turned()`, `orbited()`, `slid()`, `neared()` and `aimed()` give the camera moved. They are arithmetic: speed and keys are the program's.

### The light

A sun, on or off, and the things of the scene that shine, as many as the program names (`Light::sources`). No light comes from where nothing is.

- **A thing shines from the middle of its box.** It does not stand in its own light, and is lit by it. Of a thing with versions, the one of the shot shines. One that is hidden shines all the
  same: a lamp in the way of the picture still lights the room. A thing of several flames shines from between them; for each to throw a shadow, each has to be a thing of its own.
- **Each light throws its own shadow,** a sharp one. A place is as dark as the share of the lights that miss it, squared: missed by all, it is in full shadow; missed by one of two, a quarter as dark.
- **On a round thing of few triangles the shadow ends in one line,** where the round surface its normals tell of turns from the light, not in steps along the triangles' sides. Where that
  surface would be inside something else, as at the foot of a rock sunk in the ground, the triangle's own counts.
- **Where no light reaches anything in the picture, there is no shadow** instead of shadow all over, and `Drawing::lit` says so.

## A picture

`draw()` gives, for each pixel, how much **ink**, **shade**, **occlusion** and **grid** is on it, 0 to 255, each apart: the program colours them, and
can leave one out without drawing again. Where nothing is seen, there is nothing of any.

- **Ink:** a line where one thing stands before another, where two pieces of a mesh meet, and, paler, along an edge within one. Two flat faces in one plane
  are one wall, whatever pieces it is made of: no line parts them. An edge that ends in another surface, and a thing that is there twice, leave no specks.
- **Two lines that would run together are one:** where what is between them is no wider than twice a line and long, the weaker goes. A skirting board has its edge close by
  and is one line farther off. An outline, where something stands before what is behind it, always stays, and so do both sides of a thin thing.
- **Occlusion,** when asked for, is how much of what is round a place is shut off by something within a metre: none in the open, half where a floor meets a wall, more in a tight corner. The lights
  have no part in it: it gives depth to a room no light reaches. How strongly it is shown is the program's, and takes no drawing again. It is even on a bare wall, with no streaks. A picture
  takes some two to four times as long with it, so it is not for while the camera moves.
- **Grid:** on flat surfaces, half a metre to a square unless `gridEvery` says otherwise.
- **Subjects:** things named in `DrawOptions::subjects` are told from the rest. For each pixel, `seen` says which of them has its surface there and `lined` which has the line,
  so that a program can colour, fill or cut them out. A line between two things is the nearer one's; where they touch, a foot and the floor, it is the subject's: the floor drawn without
  the foot has no line there. What stands before a subject keeps its own. The picture itself is the same with subjects and without.
- **`fineness`** is how many rays go across a pixel and down it: 1 while the camera moves, 2 to keep.
- **The same input gives the same picture,** however many threads draw it. A picture of any height takes no more than about 200 MB while it is drawn.
- **It stops** within a few rows when asked to (`std::stop_token`), and then gives nothing.

`View` tells what object is at a point of a shot's picture, where on it, and how far. Making one goes through the whole scene, some 0.3 s for ten million triangles, and asking it
costs next to nothing: a program keeps it while the shot stays. `seenAt()` makes one for a single question.

## A check

`check()` tells of the things asked about which go through each other and which hang in the air. It tells what is so, not what is wrong: a lamp may hang, and somebody sinks into
a cushion. A program that does not call it does not carry it.

- **Through each other** are two things when a side of a triangle of one lies inside the other. It is told how far, and which way along the axes, one has to be moved to come free, by the
  shortest such move, and where they are deepest in each other. What comes free by less than `least`, a centimetre, only touches. How deep they are is not told: a post right through a thin
  board is no deeper in it than half the board.
- **An inside** is had by a piece of a mesh whose surface has no hole. One with a hole can be in another, but nothing in it; of two such whose surfaces meet, only that is told (`unsure`).
- **Joined** is what is no farther apart than `joined`, a centimetre, or meets. What is joined, through others too, to a thing that reaches as low as the lowest, stands; all else hangs, and
  is told with the nearest thing it is not joined to.
- **Versions of one thing** are not held against each other. Which are there, the program says: what is seen together, as a rule.
- **It stops** soon when asked to, and then gives nothing.

## A file is not trusted

A scene comes from an assistant, a shop or a stranger. Whatever the bytes are, `Scene::read()` returns a scene or throws `SceneError`
(or, for a scene within the limits, `std::bad_alloc` when the computer has no memory left):

| Reason | When |
|---|---|
| `NotGlb` | it is no GLB 2.0 |
| `Damaged` | it contradicts itself: data past its end, a corner that is not there, nodes that form no tree or are listed twice, a point that is no number |
| `Unsupported` | see above |
| `TooLarge` | it is past the `Limits` |
| `Empty` | there is nothing to draw |

- **`Limits`** bound the file's bytes (256 MiB), the triangles (2 000 000) and the meshes' pieces (100 000), counted as often as they are
  used: a small file can use one mesh a million times. They are checked before memory is taken for what they count, and the error tells
  how much there is and the limit, but of the pieces, which are counted no further. The defaults suit a program that says nothing; one that wants larger scenes gives its own. A scene
  takes some 150 bytes for each triangle, beside the file's bytes while it is read.
  Reading the file's description takes no more than 512 MiB: a few megabytes of JSON can ask for thousands.
- **Numbers are read the same everywhere:** the decimal mark is a point whatever the program's locale.
- **Every place read from** is checked to lie within the file and on an address fit for its numbers, in a way no large number can
  overflow. cgltf's own check, `cgltf_validate()`, does not do this and is not relied on.
- Nothing walks the nodes by recursion, so no depth of them can exhaust the stack.

`SceneError::what()` is a sentence for the person who chose the file.

## Third-party code

Downloaded when the library is configured, at a fixed version checked by its hash (`CMakeLists.txt`).

| | Version | Licence | For |
|---|---|---|---|
| [cgltf](https://github.com/jkuhlmann/cgltf) | 1.15 | MIT | reading the GLB container and its JSON |
