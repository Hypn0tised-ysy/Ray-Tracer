#!/bin/sh
limit_kb=$1
shift
ulimit -v "$limit_kb" || exit 125
exec "$@"
