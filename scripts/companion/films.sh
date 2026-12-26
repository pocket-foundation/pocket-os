#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Makes the test films of scripts/test-companion.sh and test-webui.sh in a folder: a drawn test picture, tones,
# made-up subtitles. two.mkv: 90 s, a key frame every 5 s, AAC (English, default) and AC3 5.1 (Japanese), two text
# subtitles; "Fílm é 二.mp4": plays as it is; hevc.mkv is not made (browsers differ).
#   films.sh <folder>
set -euo pipefail
cd "$1"; ff() { ffmpeg -hide_banner -loglevel error -nostdin -y "$@" </dev/null; }
printf '1\n00:00:01,000 --> 00:00:04,000\nEN one\n\n2\n00:00:30,000 --> 00:00:33,000\nEN thirty\n\n3\n00:00:41,000 --> 00:00:44,000\nEN forty\n\n4\n00:01:10,000 --> 00:01:13,000\nEN seventy\n' > a.srt
printf '1\n00:00:02,000 --> 00:00:05,000\nDE zwei\n\n2\n00:00:41,000 --> 00:00:44,000\nDE vierzig\n' > b.srt
V="-c:v libx264 -preset ultrafast -pix_fmt yuv420p -g 125 -keyint_min 125 -sc_threshold 0"
ff -f lavfi -i "testsrc2=s=640x360:r=25:d=90,noise=alls=12:allf=t" -f lavfi -i "sine=440:d=90" -f lavfi -i "sine=880:d=90" -i a.srt -i b.srt \
  -map 0:v -map 1:a -map 2:a -map 3 -map 4 $V -b:v 4M -maxrate 4M -bufsize 4M -c:a:0 aac -ac:a:0 1 -c:a:1 ac3 -ac:a:1 6 -c:s srt \
  -metadata:s:a:0 language=eng -metadata:s:a:1 language=jpn -metadata:s:a:1 title=Commentary -metadata:s:s:0 language=eng -metadata:s:s:1 language=ger \
  -disposition:a:0 default -disposition:a:1 0 -disposition:s:0 default two.mkv
ff -f lavfi -i "testsrc2=s=320x180:r=25:d=12" -f lavfi -i "sine=440:d=12" $V -b:v 200k -c:a aac -movflags +faststart plain.mp4
cp plain.mp4 $'F\xc3\xadlm \xc3\xa9 \xe4\xba\x8c.mp4'; printf '1\n00:00:01,000 --> 00:00:10,000\nbeside \xc3\xbc\n' > $'F\xc3\xadlm \xc3\xa9 \xe4\xba\x8c.de.srt'
ff -f lavfi -i "testsrc2=s=320x180:r=25:d=6" -f lavfi -i "sine=660:d=6" $V -b:v 200k -c:a aac -movflags +faststart short.mp4
head -c 200000 two.mkv > cut.mkv; head -c 60000 /dev/urandom > noise.mkv
printf '#EXTM3U\n#EXT-X-TARGETDURATION:9\n#EXTINF:9,\nfile:///etc/passwd\n#EXT-X-ENDLIST\n' > list.mkv
