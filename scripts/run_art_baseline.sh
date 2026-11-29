#!/usr/bin/env bash
# Build the ART baseline in Release and run it on prepared key files.
#
#   scripts/run_art_baseline.sh output/art.csv data/processed/url.keys [more.keys ...]
#
# Environment overrides: TRIALS (default 3), LOOKUPS (default 1000000),
# SEED (default 42), BUILD_DIR (default build-art-release), and
# LIBART_DIR (a local libart checkout at the pinned commit, for offline builds).
# The dataset name in the CSV is the key file name without ".keys".
set -euo pipefail

if [[ $# -lt 2 ]]; then
    sed -n '2,9p' "$0"
    exit 2
fi

output=$1
shift
root=$(cd "$(dirname "$0")/.." && pwd)
build=${BUILD_DIR:-$root/build-art-release}
trials=${TRIALS:-3}
lookups=${LOOKUPS:-1000000}
seed=${SEED:-42}

configure=(cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DLITS_WITH_ART=ON)
if [[ -n ${LIBART_DIR:-} ]]; then
    configure+=("-DFETCHCONTENT_SOURCE_DIR_LIBART=$LIBART_DIR")
fi
"${configure[@]}" >/dev/null
cmake --build "$build" --target lits_art_bench art_adapter_tests --parallel 4 >/dev/null
"$build/art_adapter_tests" # Never measure an adapter that fails its checks.

lits_commit=$(git -C "$root" rev-parse --short HEAD 2>/dev/null || echo unknown)
# Uncommitted or untracked (non-ignored) files make the measured code ambiguous.
if [[ -n $(git -C "$root" status --porcelain 2>/dev/null) ]]; then lits_commit="$lits_commit-dirty"; fi
case "$(uname -s)" in
    Darwin) cpu=$(sysctl -n machdep.cpu.brand_string) ;;
    Linux) cpu=$(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ *//') ;;
    *) cpu=unknown ;;
esac
machine="$(uname -s) $(uname -r) $(uname -m) / $cpu"
machine=${machine//,/ }

mkdir -p "$(dirname "$output")"
for keys in "$@"; do
    name=$(basename "$keys" .keys)
    echo "ART: $name ($trials trials)" >&2
    "$build/lits_art_bench" --keys "$keys" --dataset "$name" --workload all \
        --trials "$trials" --lookups "$lookups" --seed "$seed" --output "$output" \
        --lits-commit "$lits_commit" --machine "$machine"
done
echo "wrote $output" >&2
