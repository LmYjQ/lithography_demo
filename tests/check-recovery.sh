#!/bin/sh
set -eu

output=$(sh scripts/run-ipc-demo.sh --recover)
printf '%s\n' "$output"
printf '%s\n' "$output" | rg -q 'RECOVERING checkpoint loaded'
printf '%s\n' "$output" | rg -q 'Job COMPLETED'
printf '%s\n' "$output" | rg -q 'CMD-R01=1, CMD-R02=1, CMD-R03=1'
