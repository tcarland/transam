#!/usr/bin/env bash
#
#  Automate the setting of metadata 'TITLE' idTag of audio files 
#  by file name convention.
#
PNAME=${0##*\/}
VERSION="v26.12.31"

files=()
path=
exts=("mp3" "flac" "wav")
dryrun=0
setall=0
yes=0

artist=
album=
comment=

# -----------------------------------------------------------

usage="
$PNAME $VERSION
Adds media 'TITLE' metadata tags to files based on the filename.
This expects the filename in the format of 'artist-trackno-name.ext' 
where 'name' is the media title (ie. song name).

This is useful for first setting individual title names resulting 
directly from raw media file importing. 

Synopsis:
  $PNAME [options] <path>

Options:
  -A, --artist <artist>    Set the 'ARTIST' metadata tag to <artist>
  -a, --album <album>      Set the 'ALBUM' metadata tag to <album>
  -c, --comment <comment>  Set the 'COMMENT' metadata tag to <comment>
  -h, --help               Print this help message and exit.
  -n, --dry-run            Enables Dry Run, no changes are made.
  -S, --set-all            Additionally set Artist and Album tags 
                           from the filename format. 
  -y, --yes                Do not prompt before executing commands.
  -V, --version            Print the version number and exit.

  <path>                   Path to the file(s) to tag. 
"

# -----------------------------------------------------------

ask()
{
    local prompt="y/n"
    local default=
    local REPLY=

    while true; do
        if [ "${2:-}" = "Y" ]; then
            prompt="Y/n"
            default="Y"
        elif [ "${2:-}" = "N" ]; then
            prompt="y/N"
            default="N"
        fi

        read -r -p "$1 [$prompt] " REPLY || return 1

        if [ -z "$REPLY" ]; then
            REPLY="$default"
        fi

        case "$REPLY" in
            Y*|y*) return 0 ;;
            N*|n*) return 1 ;;
        esac
    done
}


insert_spaces() {
    local str
    str=$(printf '%s\n' "$1" | sed 's/\([a-z]\)\([A-Z]\)/\1 \2/g; s/\([A-Z]\)\([A-Z]\)/\1 \2/g')
    printf '%s\n' "$str"
}

get_title_string() {
    local str="$1"
    local title="${str%.*}"
    title="${title##*-}"
    title=$(insert_spaces "$title")
    printf '%s\n' "$title"
}

count_dashes() {
    local str="$1"
    local stripped="${str//-/}"
    printf '%d\n' $(( ${#str} - ${#stripped} ))
}

is_supported_ext() {
    local target="${1,,}"
    local e
    for e in "${exts[@]}"; do
        if [ "$e" = "$target" ]; then
            return 0
        fi
    done
    return 1
}

# -----------------------------------------------------------

# Main
rt=0

while [ $# -gt 0 ]; do
    case "$1" in
        -A|--artist)
            if [ $# -lt 2 ]; then
                echo "$PNAME Error: '$1' requires an argument." >&2
                exit 1
            fi
            artist="$2"
            shift
            ;;
        -a|--album)
            if [ $# -lt 2 ]; then
                echo "$PNAME Error: '$1' requires an argument." >&2
                exit 1
            fi
            album="$2"
            shift
            ;;
        -c|--comment)
            if [ $# -lt 2 ]; then
                echo "$PNAME Error: '$1' requires an argument." >&2
                exit 1
            fi
            comment="$2"
            shift
            ;;
        -h|--help)
            echo "$usage"
            exit 0
            ;;
        -n|--dryrun|--dry-run)
            echo " > DRYRUN enabled"
            dryrun=1
            ;;
        -S|--set*) 
            setall=1
            ;;
        -y|-Y|--y*|--Y*)
            yes=1
            ;;
        -V|--version)
            echo "$VERSION"
            exit 0
            ;;
        --)
            shift
            if [ $# -gt 0 ]; then
                path="$1"
            fi
            break
            ;;
        -*)
            echo "Unknown option: $1" >&2
            echo "$usage" >&2
            exit 1
            ;;
        *)
            path="$1"
            break
            ;;
    esac
    shift
done

if ! command -v transam >/dev/null 2>&1; then
    echo "$PNAME Error, 'transam' not found in PATH." >&2
    exit 3
fi

if [ -z "$path" ]; then
    echo "$usage"
    exit 1
fi

if [ ! -d "$path" ]; then
    echo "$PNAME Error, '$path' is not a directory." >&2
    echo ""
    echo "$usage"
    exit 1
fi

if [ "$path" != "/" ]; then
    path="${path%/}"
fi

# -----------------------------------------------------------

shopt -s nullglob
for entry in "$path"/*; do
    [ -f "$entry" ] || continue
    f="${entry##*/}"
    [[ "$f" == *.* ]] || continue
    ext="${f##*.}"
    if is_supported_ext "$ext"; then
        files+=("$f")
    fi
done
shopt -u nullglob

if [ ${#files[@]} -eq 0 ]; then
    echo "$PNAME Error, no supported audio files found in '$path'." >&2
    exit 2
fi

settags=0
tagstr=""

if [[ -n "$artist" || -n "$album" || -n "$comment" || $setall -eq 1 ]]; then
    settags=1
fi

for file in "${files[@]}"; do
    title=$(get_title_string "$file")

    if [ -z "$title" ]; then
        echo "$PNAME Error getting title from '$file'" >&2
        rt=1
        break
    fi

    tagstr="TITLE:$title"
    cnt=$(count_dashes "$file")

    if [ $settags -eq 1 ]; then
        file_artist="$artist"
        file_album="$album"

        if [ -z "$file_artist" ] && [[ $setall -eq 1 && $cnt -eq 3 ]]; then
            file_artist=$(printf '%s\n' "$file" | cut -d'-' -f1)
            file_artist=$(insert_spaces "$file_artist")
        fi
        if [ -n "$file_artist" ]; then
            tagstr="${tagstr}|ARTIST:${file_artist}"
        fi

        if [ -z "$file_album" ] && [[ $setall -eq 1 && $cnt -eq 3 ]]; then
            file_album=$(printf '%s\n' "$file" | cut -d'-' -f2)
            file_album=$(insert_spaces "$file_album")
        fi
        if [ -n "$file_album" ]; then
            tagstr="${tagstr}|ALBUM:${file_album}"
        fi

        if [ -n "$comment" ]; then
            tagstr="${tagstr}|COMMENT:${comment}"
        fi
    fi

    if [ $yes -eq 0 ]; then
        echo ""
        ask "Tag '$file' with '$tagstr'?" "Y" || continue
    fi
    
    printf " > transam -A -T '%s' -- '%s/%s'\n" "$tagstr" "$path" "$file"
    if [ $dryrun -eq 1 ]; then
        continue
    fi
    
    transam -A -T "$tagstr" -- "$path/$file"

    rt=$?
    if [ $rt -ne 0 ]; then
        echo "$PNAME Error tagging '$file'" >&2
        break
    fi
done

exit $rt
