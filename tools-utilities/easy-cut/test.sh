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
