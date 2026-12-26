#!/bin/sh
# DX LOSEHU133: ChatGPT-assisted build script, maintained/tested by DoraIX.
set -eu
cd "$(dirname "$0")"
: "${PYTHON:=python3}"
# Plain 133, with spectrum removed at the user's request. Keep FM radio.
# Never invoke upstream `all` (flashes the attached device).
make build ENABLE_CHINESE_FULL=0 ENABLE_ENGLISH=0 ENABLE_SPECTRUM=0 \
    ENABLE_FMRADIO=1 ENABLE_RAW_DCS=1 AUTHOR_STRING=DX133 \
    VERSION_STRING=0.13.3 MY_PYTHON="$PYTHON"
"$PYTHON" tests/verify-package.py
