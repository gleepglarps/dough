#!/bin/sh
exec ${PY:-python} "$(dirname "$0")/build.py" "$@"
