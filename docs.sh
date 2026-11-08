#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

usage() { echo "Usage: $0"; }
case "${1:-}" in
    '') ;;
    -h|--help) usage; exit 0 ;;
    *) usage >&2; exit 2 ;;
esac
if [[ $# -gt 1 ]]; then usage >&2; exit 2; fi

DOXYGEN=${DOXYGEN:-doxygen}
if ! command -v "$DOXYGEN" >/dev/null 2>&1; then
    echo "Doxygen is required. Install your distribution's doxygen package, then rerun $0." >&2
    exit 1
fi

"$DOXYGEN" Doxyfile
printf 'Documentation generated: %s/build/docs/html/index.html\n' "$PWD"
xdg-open "$PWD/build/docs/html/index.html" 2>/dev/null || echo 'Could not open documentation automatically; open the path above manually.' >&2
