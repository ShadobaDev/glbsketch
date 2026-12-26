# TODO

Roadmap grouped by **which semver position a change forces**, not by priority or by the order
work happens in.

**How to read this**
- The version numbers are provisional, non-binding hints — a *kind of bump*, not a schedule.
- A section is the **minimum bump the change forces**. This project is pre-1.0, so the shifted
  scale applies: a **breaking** change bumps the **MINOR**, additions and fixes bump the
  **PATCH**. "Breaking" means **removing or modifying** an existing public symbol — a changed
  signature, field, default, or semantics — not only deleting it, and it is judged over the
  *whole* change.
- A change that only forces a patch may still be **bundled into a higher release** if it ships
  alongside bigger work. The header is the floor, not an assignment.
- **Cascade.** Whichever section releases first takes its slot; the rest re-derive from the new
  baseline.

---

## Before the first release: 0.1.0

- [x] **Reading a scene:** objects, versions, sizes, limits; a wrong file refused with its reason.
- [x] **Drawing it:** lenses, lines, shadow, grid, versions, hidden objects, starting shots, the camera's moves; a command-line tool.
- [x] **Tidy lines:** no specks where two faces lie in one place, no doubled lines where parts of an object cut into each other.
- [x] **Speed** measured on a scene of about 85 000 triangles, also on four threads.
- [ ] The release workflow and how to release (`docs/GITHUB-RELEASE.md`).

## Later

- Compressed geometry (Draco, meshopt), once a file somebody wants to use needs it.
