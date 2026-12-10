#!/bin/sh
# Build and run port/recomp/tests/recomp_macros_test.cpp: the fnv_recomp.h macros the generators emit (frame slots,
# FNV_G, emulated x86 intrinsics). Linux, no game files needed. CXX=clang++ catches clashes with clang's x86 builtins.
set -e
cd "$(dirname "$0")/.."
${CXX:-c++} -std=c++17 -m64 -DFNV_GUEST_BASE_RUNTIME -fno-strict-aliasing -fwrapv -Wall -o "${TMPDIR:-/tmp}/recomp_macros_test" \
    port/recomp/tests/recomp_macros_test.cpp
"${TMPDIR:-/tmp}/recomp_macros_test"
