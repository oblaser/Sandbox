# easy-cut

A small C++17 command-line tool for cutting and merging video files, and for removing or extracting their audio. It runs `ffmpeg`/`ffprobe` for you and picks
sensible defaults, so you don't have to remember ffmpeg's flags.



## Usage

```sh
# keep 1:00 to 2:30
easy-cut cut talk.mp4 -s 1:00 -e 2:30 -o clip.mp4

# keep 45 seconds starting at 10:00
easy-cut cut talk.mp4 -s 10:00 -d 45

# frame-exact cut (re-encodes)
easy-cut cut talk.mp4 -s 00:01:02.350 -e 00:01:09.800 --accurate

# keep several parts and join them (removes everything in between)
easy-cut cut talk.mp4 -k 0:00-2:10 -k 5:45-12:00 -k 15:30- -o edited.mp4

# join files end to end
easy-cut merge intro.mp4 main.mp4 outro.mp4 -o final.mp4

# show duration / codecs / resolution
easy-cut info *.mp4   # also lists each audio track's number, language and title

# remove the audio, video stays untouched -> talk_noaudio.mp4
easy-cut rma talk.mp4

# extract the audio without re-encoding -> talk_audio.m4a (extension follows the codec;
# with several tracks or tags e.g. movie_audio2-Commentary-deu.ac3)
easy-cut extract-audio talk.mp4
easy-cut xaud movie.mkv --track 2 -o commentary.m4a   # xaud = short for extract-audio
```

Times can be written as seconds (`90`), `MM:SS` (`1:30`) or `HH:MM:SS.ms` (`00:01:30.5`).



## How it works

| Operation                 | Default                                      | Notes                                                                                                                                                                                                                                                                                                                                                                                                                   |
|---------------------------|----------------------------------------------|-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `cut`                     | **stream copy**: instant, no quality loss    | Cuts snap to the nearest keyframe, so they can be off by a fraction of a second. Use `--accurate` for frame-exact cuts.                                                                                                                                                                                                                                                                                                 |
| `cut --accurate`          | re-encode to H.264/AAC                       | Frame-exact. Slower. Quality is set with `--crf` (default 20).                                                                                                                                                                                                                                                                                                                                                          |
| `merge` (matching files)  | **stream copy** with ffmpeg's concat demuxer | Lossless and fast.                                                                                                                                                                                                                                                                                                                                                                                                      |
| `merge` (different files) | re-encode with the concat filter             | Done automatically. easy-cut prints what differs, then scales/pads every file to the first file's resolution and frame rate, and adds silence for files without audio. Output is always H.264/AAC (48 kHz stereo), so put the file whose resolution and frame rate you want first.                                                                                                                                      |
| `info`                    | read-only: runs `ffprobe`                    | Prints duration, file size and container, plus codec, resolution, frame rate and pixel format for video, and track number, codec, sample rate, channels, language and title for audio. Other streams show their codec, plus the codec tag when ffmpeg doesn't know the codec (e.g. `unknown (mett)`).                                                                                                                                                                                                                                  |
| `rma`                     | **stream copy**: drops the audio             | The video (and subtitles) are copied bit for bit; only the container is rewritten. Streams ffmpeg has no codec for (e.g. a `mett` metadata track) are dropped with a warning.                                                                                                                                                                                                                                                                                                                                      |
| `extract-audio` (`xaud`)  | **stream copy**: drops the video             | Extracts one audio track (`--track N`, default the first) unchanged. The default name is `<input>_audio[N][-TITLE][-LANGUAGE]`: `N` only if the file has several audio tracks, title and language from the track's tags (`und` is left out, unusual characters become `.`). The default file type follows the codec: AAC/ALAC `.m4a`, MP3 `.mp3`, Opus `.opus`, Vorbis `.ogg`, FLAC `.flac`, PCM `.wav`, others `.mka`. |

Use `-v` to see the exact ffmpeg commands easy-cut runs.



## Options

```
-o, --output FILE     output file (default: <input>_cut.<ext> / <first>_merged.<ext> /
                      <input>_noaudio.<ext> / <input>_audio[N][-TITLE][-LANG].<codec ext>)
-y, --yes             overwrite output
    --crf N           re-encode quality, lower = better (default 20)
    --preset NAME     x264 preset (default veryfast)
    --track N         extract-audio: audio track to extract, 1 = first (default 1)
-v, --verbose         show ffmpeg commands and output
    --no-color        no coloured output (also: NO_COLOR env var)
```



## Build & Install

### Requirements

- `ffmpeg` and `ffprobe` on your PATH
  - macOS: `brew install ffmpeg`
  - Debian/Ubuntu: `sudo apt install ffmpeg`
  - Windows: `winget install ffmpeg`
- A C++17 compiler (GCC 8+, Clang 7+, MSVC 2019+)

### GCC
```sh
g++ -std=c++17 -O2 -Wall -Wextra -o easy-cut main.cpp && sudo cp easy-cut /usr/local/bin/
```

### MSVC
> **Note:** Windows support is not built or tested yet.

Run from a Developer Command Prompt for Visual Studio:
```batch
cl /nologo /std:c++17 /O2 /EHsc /W4 main.cpp /Fe:easy-cut.exe
```
Then copy `easy-cut.exe` to a folder that is on your `PATH`.



## Test Videos

```sh
./gen-test-vid.sh
```

Creates four test clips in `videos/`:

| File                   | Video                                   | Audio                                       | Useful for                                                 |
|------------------------|-----------------------------------------|---------------------------------------------|------------------------------------------------------------|
| `step-720p.mp4`        | 1280x720, 30 fps, colour step every 5 s | 200 Hz                                      | seeing where cuts snap to keyframes (one per second)       |
| `smooth-1080p.mp4`     | 1920x1080, 25 fps, smooth colour fade   | 300 Hz                                      | merging files with a different size and frame rate         |
| `it's silent 360p.mp4` | 640x360, 30 fps, 30 s                   | none                                        | inputs without audio; spaces and quotes in names           |
| `two-audio.mkv`        | 1280x720, 30 fps, 20 s                  | AAC 200 Hz (eng) + AC3 400 Hz (deu, titled) | `extract-audio --track`, default names from title/language |
