#!/bin/bash
# Renders the clips described in a job file. See docs/guides/render-jobs.md.
exec python3 "$(cd "$(dirname "$0")" && pwd)/tools/render.py" "$@"
