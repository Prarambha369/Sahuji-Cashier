#!/usr/bin/env bash
# Builds docs/demo.gif (embedded in the README) from docs/demo.mp4.
# Usage: bash docs/make-gif.sh   (run from the repository root after `vhs docs/demo.tape`)
set -euo pipefail
ffmpeg -y -loglevel error -i docs/demo.mp4 \
  -vf "fps=8,scale=900:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=64:stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle" \
  docs/demo.gif
ls -la docs/demo.gif
