# Tama music sync: Spotify playlists -> 128 kbps MP3s + playlists + album art for the ESP32
FROM mirror.gcr.io/library/python:3.12-slim

RUN apt-get update \
 && apt-get install -y --no-install-recommends ffmpeg ca-certificates tzdata \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt
COPY tama_music ./tama_music
COPY entrypoint.sh /entrypoint.sh
RUN chmod +x /entrypoint.sh

# TrueNAS apps user/group; /data is the mounted dataset
ENV DATA_DIR=/data HOME=/data/state/home PYTHONUNBUFFERED=1 \
    PYTHONUSERBASE=/data/state/pyuser PATH=/data/state/pyuser/bin:$PATH
USER 568:568
ENTRYPOINT ["/entrypoint.sh"]
CMD ["serve"]
