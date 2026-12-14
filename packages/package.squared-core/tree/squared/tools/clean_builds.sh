#!/usr/bin/env bash
#
# squared/tools/clean_builds.sh — remove build output git does not track.
#
#   squared/tools/clean_builds.sh            list what would go, with sizes; removes nothing
#   squared/tools/clean_builds.sh --yes      remove it
#   squared/tools/clean_builds.sh --keep-cache   leave sqmake's object cache (build/sqmake/)
#
# Works on the git repository squared/ sits in: squared's own, or an app's
# that carries a copy (sqIDE, sqterm). It takes only what git ignores AND
# lies under a directory named build: build/sqmake/, build/release/,
# build/lint/ and the like. Tracked files are never touched, and neither is
# anything ignored outside a build directory (local.mk, a dist/, editor
# files). sqmake rebuilds whatever goes.
#
# Runs from anywhere: squared/ is found from this script's own path.
# Exit status: 0 done (or nothing to do), 2 usage or environment error.

set -uo pipefail

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
repo=$(git -C "$script_dir" rev-parse --show-toplevel 2>/dev/null) ||
    { echo "clean_builds.sh: squared/ is not in a git repository" >&2; exit 2; }

remove=0
keep_cache=0
for argument in "$@"; do
    case "$argument" in
        --yes) remove=1 ;;
        --keep-cache) keep_cache=1 ;;
        -h|--help) echo "usage: clean_builds.sh [--yes] [--keep-cache]"; exit 0 ;;
        *) echo "clean_builds.sh: unknown argument $argument" >&2; exit 2 ;;
    esac
done

# Ignored paths, a directory given once as a whole (its trailing /).
mapfile -t ignored < <(git -C "$repo" ls-files --others --ignored --exclude-standard --directory)

stale=()
for path in "${ignored[@]}"; do
    case "/$path" in
        */build/*) ;;
        *) continue ;;
    esac
    case "/$path" in
        */local.mk) continue ;;
    esac
    if (( keep_cache )); then
        case "/$path" in
            */build/sqmake/*) continue ;;
        esac
    fi
    stale+=("$path")
done

if (( ${#stale[@]} == 0 )); then
    echo "clean_builds.sh: no stale build output in $repo"
    exit 0
fi

( cd "$repo" && du -sh -- "${stale[@]}" )
if (( ! remove )); then
    echo "clean_builds.sh: listed only; --yes removes these"
    exit 0
fi
for path in "${stale[@]}"; do
    rm -rf -- "${repo:?}/${path:?}"
done
echo "clean_builds.sh: removed ${#stale[@]} path(s)"
