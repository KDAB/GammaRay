#!/bin/bash

#
# This file is part of GammaRay, the Qt application inspection and manipulation tool.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Contact KDAB at <info@kdab.com> for commercial licensing options.
#

# Runs the tests of a clang coverage build (see the dev-cov preset) and generates a report.
#
# Usage: tests/coverage.sh [build-dir] [extra ctest args]
#
# Outputs, inside the build dir:
#   coverage/summary.txt   - per-file summary
#   coverage/html/         - annotated sources
#   coverage/coverage.lcov - for uploading to a coverage service
#
# Set LLVM_SUFFIX (e.g. -20) to use versioned llvm tools.

set -e

BUILD_DIR=$(realpath "${1:-build-dev-cov}")
shift || true

if [ "$(uname)" = "Darwin" ]; then
  LLVM_PROFDATA="xcrun llvm-profdata"
  LLVM_COV="xcrun llvm-cov"
else
  LLVM_PROFDATA="llvm-profdata${LLVM_SUFFIX}"
  LLVM_COV="llvm-cov${LLVM_SUFFIX}"
fi

OUT_DIR="$BUILD_DIR/coverage"
PROFRAW_DIR="$OUT_DIR/profraw"
PROFDATA="$OUT_DIR/gammaray.profdata"

rm -rf "$OUT_DIR"
mkdir -p "$PROFRAW_DIR"

# %p: one file per process, as tests run in parallel and inject the probe into child processes.
# %m: one file per module, as the libraries and plugins each carry their own profile runtime.
TESTS_STATUS=0
LLVM_PROFILE_FILE="$PROFRAW_DIR/%p-%m.profraw" ctest --test-dir "$BUILD_DIR" --output-on-failure "$@" || TESTS_STATUS=$?

$LLVM_PROFDATA merge -sparse "$PROFRAW_DIR"/*.profraw -o "$PROFDATA"

# Every library, plugin, probe and executable, llvm-cov skips the ones without coverage mappings
BINARIES=()
while IFS= read -r -d '' binary; do
  BINARIES+=("$binary")
done < <(find "$BUILD_DIR/bin" "$BUILD_DIR/lib" -type f \( -perm -u+x -o -name '*.so' -o -name '*.dylib' \) -print0)

OBJECTS=("${BINARIES[0]}")
for binary in "${BINARIES[@]:1}"; do
  OBJECTS+=(-object "$binary")
done

BUILD_DIR_REGEX=$(printf '%s' "$BUILD_DIR" | sed 's/[^[:alnum:]_/-]/\\&/g')

COV_ARGS=(
  "${OBJECTS[@]}"
  -instr-profile="$PROFDATA"
  -ignore-filename-regex="(^$BUILD_DIR_REGEX/|/tests/|/examples/|/3rdparty/|/usr/|/Qt/|\.framework/)"
)

$LLVM_COV report "${COV_ARGS[@]}" | tee "$OUT_DIR/summary.txt"
$LLVM_COV show "${COV_ARGS[@]}" -format=html -show-instantiations=false -output-dir="$OUT_DIR/html"
$LLVM_COV export "${COV_ARGS[@]}" -format=lcov >"$OUT_DIR/coverage.lcov"

echo "HTML report: $OUT_DIR/html/index.html"

exit $TESTS_STATUS
