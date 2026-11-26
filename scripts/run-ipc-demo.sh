#!/bin/sh
set -eu

socket_dir=$(mktemp -d /tmp/recipe-ipc.XXXXXX)
socket_path="$socket_dir/device.sock"
server_log="build/mock-device.log"
./build/mock-device "$socket_path" >"$server_log" 2>&1 &
device_pid=$!
cleanup() {
  kill "$device_pid" 2>/dev/null || true
  wait "$device_pid" 2>/dev/null || true
  rm -f "$socket_path"
  rmdir "$socket_dir"
}
trap cleanup EXIT INT TERM

attempt=0
while [ ! -S "$socket_path" ]; do
  attempt=$((attempt + 1))
  if [ "$attempt" -ge 50 ]; then
    echo "mock-device failed to create its socket" >&2
    exit 1
  fi
  sleep 0.02
done

if [ "${1:-}" = "--recover" ]; then
  status=0
  ./build/recipe-engine config/demo-recipe.yaml --socket "$socket_path" --crash || status=$?
  if [ "$status" -ne 75 ]; then
    echo "Engine 未按预期触发故障，退出码为 $status" >&2
    exit 1
  fi
  kill -0 "$device_pid"
  ./build/recipe-engine config/demo-recipe.yaml --socket "$socket_path" --resume
else
  ./build/recipe-engine config/demo-recipe.yaml --socket "$socket_path"
fi
