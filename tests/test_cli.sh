#!/usr/bin/env bash
# End-to-end CLI test suite for the transam binary.
# Uses sox or ffmpeg (whichever is available) to synthesize WAV audio inputs.
set -euo pipefail

TRANSAM="${1:-./transam}"
if [ ! -x "$TRANSAM" ]; then
    echo "ERROR: transam binary not found at '$TRANSAM'" >&2
    exit 1
fi

TMPDIR_TEST=$(mktemp -d /tmp/transam_cli_test.XXXXXX)
trap 'rm -rf "$TMPDIR_TEST"' EXIT

gen_wav() {
    local dst="$1"
    if command -v sox >/dev/null 2>&1; then
        sox -n -r 44100 -c 2 -b 16 "$dst" synth 0.5 sine 440 2>/dev/null
    elif command -v ffmpeg >/dev/null 2>&1; then
        ffmpeg -nostdin -y -loglevel error -f lavfi \
            -i sine=frequency=440:sample_rate=44100:duration=0.5 \
            -ac 2 -c:a pcm_s16le "$dst"
    else
        echo "ERROR: Neither sox nor ffmpeg is available." >&2
        exit 1
    fi
}

echo "=== TransAM CLI End-to-End Tests ==="

# 1. Single-file WAV -> FLAC with tags
gen_wav "$TMPDIR_TEST/track01.wav"
"$TRANSAM" -t flac -T "ARTIST:CLI Artist|ALBUM:CLI Album|TITLE:Track One" "$TMPDIR_TEST/track01.wav"
test -s "$TMPDIR_TEST/track01.flac"

# 2. Verify tag listing (-l and -L)
LIST_OUT=$("$TRANSAM" -L "$TMPDIR_TEST/track01.flac")
echo "$LIST_OUT" | grep -q "ARTIST:CLI Artist"
echo "$LIST_OUT" | grep -q "TITLE:Track One"

# 3. Single-file transcode FLAC -> MP3 (decode + encode + tag copy + erase intermediate wav)
rm -f "$TMPDIR_TEST/track01.wav"
"$TRANSAM" -t mp3 -b 192 "$TMPDIR_TEST/track01.flac"
test -s "$TMPDIR_TEST/track01.mp3"
test ! -e "$TMPDIR_TEST/track01.wav"
MP3_TAGS=$("$TRANSAM" -L "$TMPDIR_TEST/track01.mp3")
echo "$MP3_TAGS" | grep -q "ARTIST:CLI Artist"
echo "$MP3_TAGS" | grep -q "ALBUM:CLI Album"

# 4. Single-file transcode with -o (type inferred from output extension) and -S (--skiptags)
"$TRANSAM" -S -o "$TMPDIR_TEST/no_tags.ogg" "$TMPDIR_TEST/track01.flac"
test -s "$TMPDIR_TEST/no_tags.ogg"
OGG_TAGS=$("$TRANSAM" -L "$TMPDIR_TEST/no_tags.ogg")
if echo "$OGG_TAGS" | grep -q "CLI Artist"; then
    echo "ERROR: -S (--skiptags) failed; tags were copied to $TMPDIR_TEST/no_tags.ogg" >&2
    exit 1
fi

# 5. Decode-only (-d) from MP3 to WAV
"$TRANSAM" -d -o "$TMPDIR_TEST/decoded_from_mp3.wav" "$TMPDIR_TEST/track01.mp3"
test -s "$TMPDIR_TEST/decoded_from_mp3.wav"

# 6. Directory transcode with -P outpath and -E (--no-erase)
mkdir -p "$TMPDIR_TEST/dir_in" "$TMPDIR_TEST/dir_out"
cp "$TMPDIR_TEST/track01.flac" "$TMPDIR_TEST/dir_in/01.flac"
cp "$TMPDIR_TEST/track01.flac" "$TMPDIR_TEST/dir_in/02.flac"
"$TRANSAM" -t m4a -b 128 -E -P "$TMPDIR_TEST/dir_out" "$TMPDIR_TEST/dir_in"
test -s "$TMPDIR_TEST/dir_out/01.m4a"
test -s "$TMPDIR_TEST/dir_out/02.m4a"
test -s "$TMPDIR_TEST/dir_out/01.wav"
test -s "$TMPDIR_TEST/dir_out/02.wav"

# 7. Track renumbering (-R -W) without fallthrough to -S
"$TRANSAM" -R -W "$TMPDIR_TEST/dir_in"
RENUM_OUT=$("$TRANSAM" -L "$TMPDIR_TEST/dir_in/02.flac")
echo "$RENUM_OUT" | grep -q "TRACKNUMBER:2"

# 8. Test bin/transetTagByName.sh (spaces in filenames + -S without artist/album state leak)
mkdir -p "$TMPDIR_TEST/tagbyname"
cp "$TMPDIR_TEST/track01.flac" "$TMPDIR_TEST/tagbyname/BandOne-AlbumOne-t01-First Song.flac"
cp "$TMPDIR_TEST/track01.flac" "$TMPDIR_TEST/tagbyname/BandTwo-AlbumTwo-t02-SecondSong.flac"
PATH="$(pwd):$PATH" bash bin/transetTagByName.sh -S -y "$TMPDIR_TEST/tagbyname"
TBN1=$("$TRANSAM" -L "$TMPDIR_TEST/tagbyname/BandOne-AlbumOne-t01-First Song.flac")
TBN2=$("$TRANSAM" -L "$TMPDIR_TEST/tagbyname/BandTwo-AlbumTwo-t02-SecondSong.flac")
echo "$TBN1" | grep -q "ARTIST:Band One"
echo "$TBN1" | grep -q "ALBUM:Album One"
echo "$TBN1" | grep -q "TITLE:First Song"
echo "$TBN2" | grep -q "ARTIST:Band Two"
echo "$TBN2" | grep -q "ALBUM:Album Two"
echo "$TBN2" | grep -q "TITLE:Second Song"

# 9. Valgrind memory leak check (if valgrind is installed)
if command -v valgrind >/dev/null 2>&1; then
    echo "Running Valgrind memory leak check..."
    valgrind --leak-check=full --error-exitcode=42 \
        "$TRANSAM" -t flac -b 256 -o "$TMPDIR_TEST/vg.flac" -W "$TMPDIR_TEST/decoded_from_mp3.wav" >/dev/null 2>&1
    valgrind --leak-check=full --error-exitcode=42 \
        "$TRANSAM" -t mp3 -o /tmp/ignored.mp3 -A -T "COMMENT:vgcheck" "$TMPDIR_TEST/vg.flac" >/dev/null 2>&1
    echo "Valgrind checks passed (0 leaks)."
fi

echo "=== All CLI Tests Passed ==="
