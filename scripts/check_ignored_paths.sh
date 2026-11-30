#!/usr/bin/env sh
set -eu

for path in tasks/todo.md tasks/lessons.md android/.local/user/debug.keystore android/output/test.apk; do
    if ! git check-ignore -q -- "$path"; then
        echo "Expected Git to ignore $path" >&2
        exit 1
    fi
done
