# Security Policy

## Supported versions

glbsketch is a small project maintained by one person. Only the **latest release** receives fixes.

| Version | Supported |
|---|---|
| Latest release | ✅ |
| Anything older | ❌ — please update first |

## Reporting a vulnerability

**Please report security issues privately, not as a public issue.**

Use GitHub's private reporting form:
**<https://github.com/ShadobaDev/glbsketch/security/advisories/new>**

Please include, as far as you can: what the issue is, the version, the compiler and platform, and a file that shows it.

This is a hobby project, so please allow a few days for a first response. You will get credit in
the advisory and release notes unless you prefer to stay anonymous.

## What is in scope

glbsketch reads scene files that may come from anybody. In scope, for any file:

- a read or write outside the memory it was given or took;
- a crash, an endless loop, or memory or time out of proportion to the `Limits` it was called with;
- opening any other file or connection.

Out of scope: a program that raises the `Limits` past what its computer holds.

Problems of the glTF parser itself are best reported to [cgltf](https://github.com/jkuhlmann/cgltf) as well; tell us too, so that
the version used here is updated.
