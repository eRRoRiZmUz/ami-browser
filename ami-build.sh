#!/usr/bin/env bash
# First build of Chromium on this Mac. Upstream build.sh starts over on each run;
# this one remembers finished steps in build/stamps, so it can be stopped and run again.
set -euo pipefail
cd "$(dirname "$0")"
ROOT=$PWD SRC=$PWD/build/src MAIN=$PWD/ungoogled-chromium STAMPS=$PWD/build/stamps
MIN_FREE_GB=15
export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
export PATH="/opt/homebrew/opt/python@3.13/libexec/bin:/opt/homebrew/bin:$PATH"
mkdir -p "$STAMPS"

free_gb() { df -g "$ROOT" | awk 'NR==2 {print $4}'; }
say() { echo "[$(date '+%m-%d %H:%M:%S')] $* (free $(free_gb) GB)"; }
step() {
  local name=$1; shift
  [ -f "$STAMPS/$name" ] && { say "skip $name"; return; }
  [ "$(free_gb)" -ge "$MIN_FREE_GB" ] || { say "STOP: disk is low"; exit 75; }
  say "start $name"
  # Not in an if or && list: that would turn set -e off inside the step.
  "$@"
  touch "$STAMPS/$name"; say "done $name"
}

tools() {
  local t
  for t in ninja esbuild greadlink node python3 /opt/homebrew/bin/tsc; do command -v "$t"; done
  python3 -c 'import sys; assert sys.version_info[:2] == (3, 13), sys.version'
}
metal() { until xcrun metal --version 2>/dev/null; do sleep 20; done; }
unpack() { python3 retrieve_and_unpack_resource.py -d -g arm64; }
patch_source() {
  python3 "$MAIN/utils/prune_binaries.py" "$SRC" "$MAIN/pruning.list"
  python3 "$MAIN/utils/patches.py" apply "$SRC" "$MAIN/patches" "$ROOT/patches"
}
substitute() {
  python3 "$MAIN/utils/domain_substitution.py" apply -r "$MAIN/domain_regex.list" -f "$MAIN/domain_substitution.list" "$SRC"
}
toolchain() {
  while [ -n "$(ls build/pre 2>/dev/null)" ] && pgrep -f "xargs -P 3 -L 1" >/dev/null; do sleep 5; done
  mkdir -p "$SRC/third_party/llvm-build/Release+Asserts" "$SRC/third_party/rust-toolchain/bin"
  python3 retrieve_and_unpack_resource.py -p arm64
}
esbuild_module() {
  npm install --prefix build/esbuild-node --no-save --package-lock=false --no-bin-links --ignore-scripts \
    --omit=optional --no-audit --no-fund "esbuild@$(esbuild --version)"
  rm -rf "$SRC/third_party/devtools-frontend/src/node_modules/esbuild"
  ln -s "$ROOT/build/esbuild-node/node_modules/esbuild" "$SRC/third_party/devtools-frontend/src/node_modules/esbuild"
}
gn_tool() { (cd "$SRC"; mkdir -p out/Default; CXX=clang++ ./tools/gn/bootstrap/bootstrap.py -o out/Default/gn --skip-generate-buildfiles); }
bindgen() { (cd "$SRC"; ./tools/rust/build_bindgen.py --skip-test); }
crubit() { ./build_crubit.sh; }
configure() {
  cat "$MAIN/flags.gn" flags.macos.gn > "$SRC/out/Default/args.gn"
  # shortcut: no profile-guided or link-time optimization, so the result is slower than
  # a release; turn both back on for a version that users get.
  printf '%s\n' 'target_cpu = "arm64"' 'chrome_pgo_phase = 0' 'use_thin_lto = false' 'symbol_level = 0' >> "$SRC/out/Default/args.gn"
  (cd "$SRC"; ./out/Default/gn gen out/Default --fail-on-unused-args)
}
compile() {
  nice -n 10 ninja -C "$SRC/out/Default" -j "${JOBS:-8}" chrome &
  local pid=$!
  while kill -0 "$pid" 2>/dev/null; do
    if [ "$(free_gb)" -lt "$MIN_FREE_GB" ]; then
      say "STOP: disk is low, run again to go on"; kill -INT "$pid"; wait "$pid" || true; exit 75
    fi
    sleep 20
  done
  wait "$pid"
}

step tools tools
step unpack unpack
step patch patch_source
step substitute substitute
step toolchain toolchain
step esbuild esbuild_module
step gn gn_tool
step bindgen bindgen
step crubit crubit
step configure configure
step metal metal
step compile compile
say "ALL DONE: $SRC/out/Default/Chromium.app"
