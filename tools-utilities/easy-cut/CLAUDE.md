# CLAUDE.md

Guidance for Claude (or any AI coding assistant) working on this repository.

## Project

`easy-cut` is a small C++17 command-line tool that cuts and merges video files.
It does not link FFmpeg's C libraries. Instead it builds argument lists and runs the
`ffmpeg` / `ffprobe` executables found on PATH.

- Single source file: `main.cpp` (~930 lines). There is no line count that triggers a split:
  never propose splitting for length alone. Every plan must give, for each file it touches,
  the current and new line count or the delta (e.g. `main.cpp: 927 → 990 (+63)`), so the user
  can decide. If a split is ever decided, split along the existing sections
  (process utils, probing, cut, merge, rma/extract-audio, CLI) and use this layout:
  - source files go into `src/`
  - the makefile goes into `build/make/`
  - a Visual Studio project, if one is added, goes into `build/vs/`
- No third-party dependencies: standard library only (no JSON lib, no CLI-parsing lib).
- Commands: `cut`, `merge`, `info`, `rma` (remove audio), `extract-audio` (alias `xaud`; keeps
  only the audio). The help text lives in `usage()` in main.cpp.

## Build & test

```sh
g++ -std=c++17 -O2 -Wall -Wextra -o easy-cut main.cpp
```

```batch
:: MSVC, from a Developer Command Prompt
cl /nologo /std:c++17 /O2 /EHsc /W4 main.cpp /Fe:easy-cut.exe
```

The build must stay warning-free with `-Wall -Wextra` (GCC/Clang) and `/W4` (MSVC).
Keep the compiler commands in `readme.md` ("Build & Install") in sync with these.

There is no test suite yet. Test by hand with the clips from `./gen-test-vid.sh` (written to
`videos/`, git-ignored). It makes a 720p/30 fps clip with audio, a 1080p/25 fps clip with audio,
a 360p clip without audio whose name contains a space and a quote, and a 720p `.mkv` with
two audio tracks (AAC + AC3). `./test.sh` runs a set of cases from the project root and stops
at the first failure; it writes to `out/`, which must be empty (outputs are not overwritten).
By hand:

```sh
./gen-test-vid.sh
cd videos
../easy-cut cut step-720p.mp4 -s 0:05 -e 0:12 -o cut.mp4
../easy-cut cut step-720p.mp4 -k 0-3 -k 10-14 -k 170- -o multi.mp4
../easy-cut merge step-720p.mp4 smooth-1080p.mp4 "it's silent 360p.mp4" -o merged.mp4
ffprobe -v error -show_entries format=duration -of csv=p=0 merged.mp4
```

When a new case needs a test clip, add it to `gen-test-vid.sh` and to the table in `readme.md`.

Always test file names with spaces and with quotes, mismatched merge inputs, and
inputs without audio.

## Design decisions (keep these unless asked to change them)

- **Lossless by default.** `cut` uses `-c copy`, so cuts snap to keyframes.
  `--accurate` re-encodes (libx264 + AAC, `--crf` default 20, `--preset` default `veryfast`).
- **Merge picks its own strategy.** If the `signature()` fields match across inputs
  (video codec, size, pix_fmt, frame rate; audio codec, rate, channels), it uses the
  concat demuxer with stream copy. Otherwise it uses the concat filter. Every input is
  scaled/padded to the first file's size and frame rate, and inputs without audio get
  `anullsrc` silence. `difference()` tells the user why it is re-encoding.
- **`rma` / `extract-audio` are stream copy only**, never re-encode: the kept streams stay
  bit for bit.
  `rma` maps `0` minus `0:a`, and also minus every stream ffprobe reports as codec `unknown`
  (e.g. the `mett` timed-metadata track of phones/action cams, which ffmpeg can't mux), with a
  warning; `extract-audio` maps one audio track (`--track N`, 1-based) and
  picks the default output extension from the codec via `audio_ext()` (unknown codecs: `.mka`).
  Its default name is `<stem>_audio[N][-TITLE][-LANGUAGE]` (`audio_tag()`): `N` only with several
  audio tracks, language `und` left out, tag values cleaned by `file_label()` (other characters
  -> `.`, max 40 bytes).
- **Multi-range cuts** (`-k` repeated) cut each part into a temp dir, then concat-copy the parts.
- **Running processes:** every command goes through `run_process(args, Output::…)`, which
  starts the program directly, never through a shell: `posix_spawnp` on POSIX,
  `CreateProcessA` on Windows. Never use `system()` / `popen()` and never build a command
  string by hand: always pass a `std::vector<std::string>` of arguments. On Windows,
  `quote_arg()` quotes for the child's CommandLineToArgvW parsing; on POSIX, `join_cmd()` is
  only used to show the command with `-v`.
- **Windows is not built or tested yet.** The `_WIN32` code paths (including `run_process`)
  have never been compiled or run. Treat them as a draft and say so when changing them.
- **Probing:** `ffprobe -of flat` is parsed with regexes into `MediaInfo`.
  Add new fields to the `-show_entries` list in `probe()`. Stream tags are stored as
  `tags.<name>` (e.g. `tags.language`); `flat_value()` strips the quotes and unescapes.
- **Errors:** throw `Error` with a message the user can act on. `main` prints
  `easy-cut: error: …` and exits 1. ffmpeg failures show the last 15 log lines
  and delete the output (`run_ffmpeg` treats its last argument as the output file);
  `-v` streams the full output and prints the command.
- **Safety:** never overwrite an existing output without `-y`, and never write to an input, not
  even with `-y` (`check_output()` compares with `fs::equivalent`, so `./a.mp4` = `a.mp4`).

## Conventions

- C++17, 4-space indent, ~100-column lines, `snake_case` functions, `PascalCase` structs.
- Output wording: short, lowercase error messages; status lines like
  `Cutting X -> Y  [mode]` / `Done: Y`.
- Colour: errors print a bright red prefix, warnings (via `warn()`) a bright yellow one,
  `Done:` bright green. Only the prefix is coloured, only on a terminal, and it is off with
  `--no-color` / `NO_COLOR`.
- Keep `usage()` and `readme.md` in sync when adding or changing options.

## Ideas not yet done

- Optional build that links libavformat/libavcodec for a single binary with no ffmpeg needed
- `split` command (into N parts or every N seconds)
- Automated tests (e.g. a shell script, run with CTest)
- Build and test on Windows (MSVC). The CreateProcess runner exists but has never been run.
- Unicode file names on Windows: `main` gets arguments in the ANSI code page and the runner
  uses `CreateProcessA`, so names outside that code page break. Fix: UTF-8 args from
  `GetCommandLineW`, `CreateProcessW`, and `fs::u8path` for file checks.
