#!/bin/sh
# Run from the project root. Retain the original AAC mix and frame timing.
set -eu
"${FFMPEG:-ffmpeg}" -v error -y -i docs/media/Brink-Courier.mp4 \
  -vf "scale=960:540:flags=lanczos,pad=960:544:0:2,setsar=1" \
  -c:v libx264 -profile:v baseline -level:v 3.1 -pix_fmt yuv420p -crf 18 \
  -maxrate 5000k -bufsize 5000k -g 48 -refs 2 -c:a copy -movflags +faststart assets/intro.mp4
