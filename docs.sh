#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

usage() { echo "Usage: $0 [generate]"; }
case "${1:-}" in
    ''|generate) ;;
    -h|--help) usage; exit 0 ;;
    *) usage >&2; exit 2 ;;
esac
if [[ $# -gt 1 ]]; then usage >&2; exit 2; fi

if [[ ${1:-} == generate ]]; then
    DOXYGEN=${DOXYGEN:-doxygen}
    if ! command -v "$DOXYGEN" >/dev/null 2>&1; then
        echo "Doxygen not found; HTML was not regenerated. Install Doxygen and run ./docs.sh generate." >&2
        exit 1
    fi
    "$DOXYGEN" Doxyfile
    printf 'Documentation generated: %s/docs/html/index.html\n' "$PWD"
    exit 0
fi

HTML="$PWD/docs/html/index.html"
if [[ ! -f "$HTML" ]]; then
    echo "Documentation not found. Run ./docs.sh generate first." >&2
    exit 1
fi
case "$(uname -s)" in
    Linux) xdg-open "$HTML" ;;
    Darwin) open "$HTML" ;;
    *) printf 'Open this file in your browser: %s\n' "$HTML" ;;
esac
