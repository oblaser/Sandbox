#!/bin/sh
# Generates test clips for easy-cut in videos/ next to this script.
set -e
cd "$(dirname "$0")"
mkdir -p videos
cd videos

ff() { ffmpeg -hide_banner -loglevel error -y "$@"; }

# 720p 30 fps with audio, colour steps every 5 s
echo "step-720p.mp4"
ff -f lavfi -i "color=c=red:size=1280x720:rate=30:duration=180,hue=h='floor(t/5)*47',format=yuv420p" \
   -f lavfi -i "sine=f=200:duration=180" -c:v libx264 -g 30 -c:a aac -b:a 64k -shortest step-720p.mp4

# 1080p 25 fps with audio, smooth colour fade (other size and frame rate, for re-encoding merges)
echo "smooth-1080p.mp4"
ff -f lavfi -i "color=c=red:size=1920x1080:rate=25:duration=180,hue=h='t/180*235',format=yuv420p" \
   -f lavfi -i "sine=f=300:duration=180" -c:v libx264 -g 25 -c:a aac -b:a 64k -shortest smooth-1080p.mp4

# 360p 30 fps without audio; the space and the quote in the name test argument quoting
echo "it's silent 360p.mp4"
ff -f lavfi -i "color=c=blue:size=640x360:rate=30:duration=30,hue=h='floor(t/5)*47',format=yuv420p" \
   -c:v libx264 -g 30 "it's silent 360p.mp4"

# 720p 30 fps with two audio tracks: AAC 200 Hz (track 1, eng) and AC3 400 Hz (track 2, deu, titled), for extract-audio
# --track and its default names; the title has a quote and a space
echo "two-audio.mkv"
ff -f lavfi -i "color=c=green:size=1280x720:rate=30:duration=20,format=yuv420p" \
   -f lavfi -i "sine=f=200:duration=20" -f lavfi -i "sine=f=400:duration=20" \
   -map 0 -map 1 -map 2 -c:v libx264 -g 30 -c:a:0 aac -b:a:0 64k -c:a:1 ac3 -b:a:1 128k \
   -metadata:s:a:0 language=eng -metadata:s:a:1 language=deu \
   -metadata:s:a:1 "title=Director's Commentary" -shortest two-audio.mkv

echo "Done: $(pwd)"
