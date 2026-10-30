#!/bin/bash
# copies the app of each run into its own directory and builds it there
set -e
root=$(cd "$(dirname "$0")" && pwd)
for run in "$@"; do
    task=${run%%-*}
    case $task in
    T1 | T3 | T4) app=budget ;;
    T2 | T5) app=tasks ;;
    esac
    dir=${RUNS:-/tmp/gammaray-agent-eval}/$run
    rm -rf "$dir"
    mkdir -p "$dir"
    cp -r "$root/$app" "$dir/$app"
    rm -rf "$dir/$app/build"
    (cmake -S "$dir/$app" -B "$dir/$app/build" -G Ninja -DCMAKE_PREFIX_PATH="${QT_PREFIX:?set QT_PREFIX to the Qt installation}" -DCMAKE_BUILD_TYPE=Debug >/dev/null && cmake --build "$dir/$app/build" >/dev/null && echo "$run built") &
done
wait
