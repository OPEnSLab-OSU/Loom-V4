#!/bin/sh

if ! python3 -c 'import sys; sys.exit(sys.version_info < (3, 11))' >/dev/null 2>&1; then
    echo 'Install Python 3.11 or newer, then run Run-LTE-Bench.sh again.' >&2
    exit 2
fi

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd) || exit 2
exec python3 "$script_dir/bench_console.py" "$@"
