# Cutting a release

**The model:** a release is a pushed git tag `X.Y.Z` (bare semver, no `v` prefix). glbsketch is built from its sources by the
program that uses it, so the tag *is* the release: nothing is built or attached. Programs pin the tag, so it is never moved
once pushed.

Pushing the tag starts the [`Release`](../.github/workflows/release.yml) workflow:

1. a check that the tagged commit is on `main` and that [`CI`](../.github/workflows/ci.yml) passed on it. CI runs on every push
   to `main`, so the release does not test it again: it waits for that run to end, and fails if the run does;
2. a check that the tag equals the `VERSION` in `CMakeLists.txt` and that `docs/CHANGELOG.md` has a section for it;
3. a GitHub Release whose notes are that section.

## 0. Pre-flight

- `VERSION` in `CMakeLists.txt` is the one you are releasing; nothing else holds it but the example in `README.md`.
- `docs/CHANGELOG.md` has `## [X.Y.Z] — YYYY-MM-DD` with what a user notices.
- Everything is on `main`. CI may still be running there: the release waits for it.

## 1. Dry run (recommended)

GitHub → **Actions** → **Release** → **Run workflow** on `main`. It does everything except publish. A red run costs nothing; a
red tag points at a commit that is no release.

## 2. Publish

```bash
git checkout main
git pull
git tag -a 0.1.0 -m "glbsketch 0.1.0"
git push origin 0.1.0
```

## 3. Verify

- **Actions** → the Release run is green, and **Releases** has the version with its notes.
- A program that pins the tag configures and builds. `tests/consumer` is such a program; for it to take the tag from GitHub,
  give its `FetchContent_Declare` the lines of `README.md` in place of `SOURCE_DIR`.

## 4. Then Platemaker

Bump the version it pins.

## Rollback

A tag somebody already fetched cannot be taken back. If a release is broken, fix it and publish the next patch version. Delete a
tag only if it was pushed by mistake minutes ago, and delete its Release on GitHub too:

```bash
git tag -d 0.1.0
git push origin :refs/tags/0.1.0
```
