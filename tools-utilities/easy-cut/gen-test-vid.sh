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

echo "Done: $(pwd)"
