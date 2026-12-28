#!/usr/bin/env bash
set -Eeuo pipefail
export LC_ALL=C
trap 'inconclusive "unexpected harness failure at line $LINENO"' ERR

inconclusive() {
    printf 'Inconclusive: %s\n' "$1" >&2
    exit 2
}

# Capture before previewing: neither head nor a pipe can replace the command status.
capture() {
    local name=$1
    shift
    printf '%q ' "$@" > "$out/$name.command"
    printf '\n' >> "$out/$name.command"
    if "$@" > "$out/$name.log" 2>&1; then
        status=0
    else
        status=$?
    fi
    printf '%s\n' "$status" > "$out/$name.status"
    printf '%s: exit %s\n' "$name" "$status"
    head -n 15 -- "$out/$name.log"
}

probe_result() {
    local log=$1 rc=$2
    if ! grep -Fq 'Tool was started and is using the OMPT interface.' "$log"; then
        return 2
    fi
    if [[ $rc == 99 ]] && grep -q '^WARNING: ThreadSanitizer: data race' "$log"; then
        return 1
    fi
    if [[ $rc == 0 ]] && ! grep -Eq '^(WARNING|FATAL): ThreadSanitizer:' "$log"; then
        return 0
    fi
    return 2
}

if (( $# > 1 )) || [[ ${1:-} != '' && ${1:-} != --self-test ]]; then
    inconclusive 'usage: bash scripts/check-threadsanitizer.sh [--self-test]'
fi
out=$(mktemp -d "${TMPDIR:-/tmp}/desert-tsan.XXXXXX")
printf 'Evidence: %s\n' "$out"

if [[ ${1:-} == --self-test ]]; then
    capture failed bash -c 'printf "%s\n" "Tool was started and is using the OMPT interface." {1..20} LAST; exit 7'
    [[ $status == 7 && $(<"$out/failed.status") == 7 ]]
    grep -qx LAST "$out/failed.log"
    result=0
    probe_result "$out/failed.log" "$status" || result=$?
    [[ $result == 2 ]]
    probe_result "$out/failed.log" 0
    for rc in 99 124; do
        result=0
        probe_result "$out/failed.log" "$rc" || result=$?
        [[ $result == 2 ]]
    done
    printf 'WARNING: ThreadSanitizer: data race\n' >> "$out/failed.log"
    result=0
    probe_result "$out/failed.log" 99 || result=$?
    [[ $result == 1 ]]
    capture timed-out timeout -k 1 0.1 sleep 5
    [[ $status == 124 && $(<"$out/timed-out.status") == 124 ]]
    result=0
    probe_result "$out/timed-out.log" "$status" || result=$?
    [[ $result == 2 ]]
    printf 'Harness self-test passed\n'
    exit 0
fi

script=$(realpath -- "${BASH_SOURCE[0]}")
cd -- "$(dirname -- "$script")/.."
cxx=${TSAN_CXX:-clang++-18}
llvm_lib=${TSAN_LLVM_LIBDIR:-/usr/lib/llvm-18/lib}
command -v "$cxx" >/dev/null || inconclusive "compiler not found: $cxx"
command -v timeout >/dev/null || inconclusive 'GNU timeout is required'
[[ -f "$llvm_lib/libomp.so" && -f "$llvm_lib/libarcher.so" ]] || inconclusive "missing libomp or Archer in $llvm_lib"
llvm_lib=$(cd -- "$llvm_lib" && pwd -P)

export TSAN_OPTIONS='halt_on_error=1:exitcode=99:ignore_noninstrumented_modules=1'
export OMP_TOOL=enabled OMP_TOOL_LIBRARIES="$llvm_lib/libarcher.so" OMP_TOOL_VERBOSE_INIT=stdout
export OMP_DYNAMIC=false OMP_THREAD_LIMIT=8
{
    git rev-parse HEAD
    git status --short
    uname -srmo
    "$cxx" --version
    sha256sum "$llvm_lib/libomp.so" "$llvm_lib/libarcher.so" "$script"
    printf 'TSAN_OPTIONS=%s\nOMP_TOOL=%s\nOMP_TOOL_LIBRARIES=%s\nOMP_TOOL_VERBOSE_INIT=%s\nOMP_DYNAMIC=%s\nOMP_THREAD_LIMIT=%s\n' \
        "$TSAN_OPTIONS" "$OMP_TOOL" "$OMP_TOOL_LIBRARIES" "$OMP_TOOL_VERBOSE_INIT" "$OMP_DYNAMIC" "$OMP_THREAD_LIMIT"
} > "$out/metadata.txt"
git diff --binary HEAD -- Code "$script" > "$out/source.patch"

cat > "$out/empty.cpp" <<'CPP'
int main() { return 0; }
CPP
cat > "$out/openmp.cpp" <<'CPP'
int main() {
    int count = 0;
#pragma omp parallel num_threads(2) reduction(+:count)
    count += 1;
    return count == 2 ? 0 : 1;
}
CPP
cat > "$out/simulation.cpp" <<'CPP'
#include "desert.h"
#include <cstdlib>

int main() {
    std::srand(1);
    DuneSediment dune(Box2D(Vector2(0), Vector2(256)), 3, 5, Vector2(3, 0));
    dune.SimulationStepMultiThreadAtomic();
}
CPP

flags=(-std=c++14 -O1 -g -fsanitize=thread -no-pie)
openmp=(-fopenmp -idirafter "$llvm_lib/clang/18/include" -L"$llvm_lib" -Wl,-rpath,"$llvm_lib")
capture build-empty timeout -k 5 120 "$cxx" "${flags[@]}" "$out/empty.cpp" -o "$out/empty"
[[ $status == 0 ]] || inconclusive 'empty smoke build failed'
for i in 1 2 3; do
    capture "empty-$i" timeout -k 2 10 "$out/empty"
    if [[ $status != 0 ]] || grep -Eq '^(WARNING|FATAL): ThreadSanitizer:' "$out/empty-$i.log"; then
        inconclusive "empty smoke run $i failed"
    fi
done

capture build-openmp timeout -k 5 120 "$cxx" "${flags[@]}" "${openmp[@]}" "$out/openmp.cpp" -o "$out/openmp"
[[ $status == 0 ]] || inconclusive 'OpenMP smoke build failed'
for i in 1 2 3; do
    capture "openmp-$i" timeout -k 2 10 "$out/openmp"
    probe_result "$out/openmp-$i.log" "$status" || inconclusive "OpenMP/Archer smoke run $i failed"
done

capture build-simulation timeout -k 5 120 "$cxx" "${flags[@]}" "${openmp[@]}" -ICode/Include \
    "$out/simulation.cpp" Code/Source/desert.cpp Code/Source/desert-flow.cpp Code/Source/desert-simulation.cpp -o "$out/simulation"
[[ $status == 0 ]] || inconclusive 'simulation probe build failed'
for i in 1 2 3 4 5; do
    capture "simulation-$i" timeout -k 2 20 "$out/simulation"
    result=0
    probe_result "$out/simulation-$i.log" "$status" || result=$?
    case $result in
        0) ;;
        1) printf 'Race reported in simulation run %s\n' "$i"; exit 1 ;;
        *) inconclusive "simulation run $i did not complete a qualified check" ;;
    esac
done
printf 'No race reported in 5 simulation runs\n'
