#!/bin/bash
# upstream-watch.sh [upstream ref, default opende/master]
# Lists the blocks named in upstream-watch.txt that OpenDE changed between the commit this branch is built on and
# the given ref. Run it before a merge: each block listed needs its change carried into our file by hand.
cd "$(dirname "$0")/.." || exit 1
ref=${1:-opende/master}
base=$(git merge-base HEAD "$ref") || exit 1
block() { # commit, file, first line
    git show "$1:$2" 2>/dev/null | awk -v start="$3" '
        !on { t = $0; sub(/^ +/, "", t); if (index(t, start) == 1) { on = 1; indent = length($0) - length(t) } }
        on { print; t = $0; sub(/^ +/, "", t); if (NR > first && length($0) - length(t) == indent && (t == "}" || t == "};")) exit }
        on && !first { first = NR }'
}
changed=0
while IFS='|' read -r file start ours; do
    case "$file" in ''|'#'*) continue ;; esac
    old=$(block "$base" "$file" "$start")
    new=$(block "$ref" "$file" "$start")
    if [ -z "$old" ]; then echo "NOT FOUND at the base: $file: $start"; changed=1
    elif [ -z "$new" ]; then echo "GONE upstream: $file: $start -> $ours"; changed=1
    elif [ "$old" != "$new" ]; then echo "CHANGED upstream: $file: $start -> $ours"; changed=1
    fi
done < scripts/upstream-watch.txt
[ $changed = 0 ] && echo "no watched block changed between ${base:0:7} and $ref"
exit $changed
