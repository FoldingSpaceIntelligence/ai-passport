#!/usr/bin/env bash
# Launch from Finder or the terminal. Never install into system Python or the IDF environment.
set -eu
cd "$(dirname "$0")"
umask 077
if [[ ${1:-} == build ]]; then
    shift
    exec python3 studio/build.py "$@"
fi
venv=build/studio-venv
if [[ ! -x "$venv/bin/python" ]]; then python3 -m venv "$venv"; fi
if ! cmp -s studio/requirements.txt "$venv/installed.txt"; then
    "$venv/bin/python" -m pip install --only-binary=:all: -r studio/requirements.txt
    cp studio/requirements.txt "$venv/installed.txt"
fi
exec "$venv/bin/python" studio/server.py "$@"
