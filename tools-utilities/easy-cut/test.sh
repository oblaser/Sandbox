#!/bin/sh
set -e

mkdir -p out

./easy-cut cut videos/step-720p.mp4 -s 3 -e 00:10 -o out/00.mp4

./easy-cut cut videos/step-720p.mp4 -s 1:08 -d 7 -o out/01.mp4

./easy-cut cut "videos/it's silent 360p.mp4" -s 0 -d 2 -o out/02.mp4

./easy-cut cut "videos/smooth-1080p.mp4" -k 1:03-01:05 -k 02:57-1:00:00 -o "out/03 it's smooth.mp4"

./easy-cut merge out/00.mp4 out/01.mp4 -o "out/it's merged - same.mp4"
./easy-cut merge out/00.mp4 out/01.mp4 -o "out/it's merged - same.mkv"

./easy-cut merge out/00.mp4 out/01.mp4 out/02.mp4 "out/03 it's smooth.mp4" -o "out/it's merged - all.mp4"


# ---- rma / extract-audio

# runs a command that must fail
fails() {
    if "$@"; then echo "test.sh: expected a failure: $*" >&2; exit 1; fi
}

# compares the packets of one stream (size + md5 per packet) of two files, so the check is
# that the stream was copied bit for bit
same_stream() {
    a=$(ffmpeg -v error -i "$1" -map "$2" -c copy -f framemd5 - | grep -v '^#' | cut -d, -f5,6)
    b=$(ffmpeg -v error -i "$3" -map "$4" -c copy -f framemd5 - | grep -v '^#' | cut -d, -f5,6)
    if [ -z "$a" ] || [ "$a" != "$b" ]; then
        echo "test.sh: $1 ($2) and $3 ($4) differ" >&2
        exit 1
    fi
}

./easy-cut rma videos/step-720p.mp4 -o out/10-noaudio.mp4
same_stream videos/step-720p.mp4 0:v out/10-noaudio.mp4 0:v
fails ./easy-cut rma videos/step-720p.mp4 -o out/10-noaudio.mp4             # exists, no -y
cp videos/step-720p.mp4 out/13-input.mp4
fails ./easy-cut rma out/13-input.mp4 -o out/13-input.mp4 -y                # output is the input
fails ./easy-cut cut out/13-input.mp4 -s 1 -o ./out/13-input.mp4 -y         # same file, other path
fails ./easy-cut merge out/00.mp4 out/13-input.mp4 -o out/13-input.mp4 -y
same_stream videos/step-720p.mp4 0:v out/13-input.mp4 0:v                   # input still intact
./easy-cut rma videos/step-720p.mp4 -o out/10-noaudio.mp4 -y
./easy-cut rma videos/two-audio.mkv -o "out/11 it's silent.mkv"
fails ./easy-cut rma "videos/it's silent 360p.mp4" -o out/12.mp4            # no audio to remove

./easy-cut extract-audio videos/step-720p.mp4 -o out/20.m4a
same_stream videos/step-720p.mp4 0:a out/20.m4a 0:a
./easy-cut extract-audio videos/step-720p.mp4 -o "out/21 it's audio.mka"
fails ./easy-cut extract-audio videos/step-720p.mp4 -o out/22.mp3           # aac can't go into .mp3
fails ./easy-cut extract-audio "videos/it's silent 360p.mp4" -o out/23.m4a  # no audio
fails ./easy-cut rma out/20.m4a -o out/24.m4a                               # no video

./easy-cut extract-audio videos/two-audio.mkv -o out/25-track1.m4a          # warns about 2 tracks
same_stream videos/two-audio.mkv 0:a:0 out/25-track1.m4a 0:a
./easy-cut xaud videos/two-audio.mkv --track 2 -o out/26-track2.ac3
same_stream videos/two-audio.mkv 0:a:1 out/26-track2.ac3 0:a
fails ./easy-cut xaud videos/two-audio.mkv --track 3 -o out/27.ac3
fails ./easy-cut extract-audio videos/two-audio.mkv --track 0 -o out/28.ac3
fails ./easy-cut cut videos/two-audio.mkv --track 2 -o out/29.mkv           # extract-audio-only option

# default output names (written next to the input, so remove them again):
# _audio[N][-TITLE][-LANGUAGE], N only with several tracks, language "und" left out
defaults="videos/two-audio_noaudio.mkv videos/step-720p_audio.m4a videos/two-audio_audio1-eng.m4a
videos/two-audio_audio2-Director.s.Commentary-deu.ac3"
rm -f $defaults
./easy-cut rma videos/two-audio.mkv
./easy-cut extract-audio videos/step-720p.mp4
./easy-cut extract-audio videos/two-audio.mkv
./easy-cut xaud videos/two-audio.mkv --track 2
ls $defaults
rm -f $defaults

# info numbers the audio tracks and shows language and title
info=$(./easy-cut info videos/two-audio.mkv)
echo "$info"
echo "$info" | grep -q 'audio 1 .*\[eng\]'
echo "$info" | grep -q "audio 2 .*\[deu\]  \"Director's Commentary\""

echo "test.sh: all passed"
