#!/bin/sh
# YouTube changes often and yt-dlp keeps up with frequent releases. Optionally pull the newest
# yt-dlp into the dataset at start (user site-packages win over the image's copy).
set -e
mkdir -p "$HOME" "$PYTHONUSERBASE" 2>/dev/null || true
if [ "${UPDATE_YTDLP_ON_START:-true}" = "true" ]; then
  pip install --user --quiet --disable-pip-version-check --no-warn-script-location -U "yt-dlp[default]" \
    || echo "yt-dlp update failed; using the version in the image"
fi
exec python -m tama_music "$@"
