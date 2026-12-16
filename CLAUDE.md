# Sandbox

This repository is a collection of small tests, experiments, and tools that aren't worth a repository of their own.

## Structure

- There is no common build system or shared code at the root. Each item is independent.
- A subdirectory at **any depth** may be its own self-contained "project". It may be:
  - a full project with the classic layout (e.g. `doc/`, `src/`, `build/`, ...), or
  - a minimal one with just a main file and a readme.
- Projects may have their own `CLAUDE.md`. When working inside a project, follow its `CLAUDE.md` (and readme) for build,
  run, and style conventions; those take precedence over this file.
- Directories that only group projects (e.g. `tools-utilities/`, `archive/`) are not projects themselves.

## Project CLAUDE.md files

Project-specific instructions belong in that project's `CLAUDE.md`, not in this file and not in Claude's machine-local
memory. Keep this list up to date when adding or removing a project `CLAUDE.md`:

- [`tools-utilities/easy-cut/CLAUDE.md`](tools-utilities/easy-cut/CLAUDE.md): C++17 video cut/merge tool (wraps
  `ffmpeg`)

## Working here

- Keep changes scoped to the project you are working on; don't refactor across unrelated projects.
- Work out a project's root from its own files (readme, CLAUDE.md, build files) rather than assuming it is a top-level
  directory.
