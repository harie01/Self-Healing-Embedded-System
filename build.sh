#!/usr/bin/env bash
set -euo pipefail
CC="${CC:-gcc}"
CFLAGS="-std=c99 -O2 -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion -Ic_core/include"
CORE_SRCS="c_core/src/aegismem_ecc.c c_core/src/aegismem_sim_hal.c c_core/src/aegismem_journal.c c_core/src/aegismem_engine.c"

echo "[1/5] Strict syntax & static analysis..."
$CC $CFLAGS -fsyntax-only $CORE_SRCS c_core/src/aegismem_cli.c tests/test_c_core.c

echo "[2/5] Building shared library & CLI..."
$CC $CFLAGS -fPIC -shared -o c_core/libaegismem.so $CORE_SRCS c_core/src/aegismem_cli.c
$CC $CFLAGS -DAEGIS_BUILD_CLI -o c_core/aegismem_cli $CORE_SRCS c_core/src/aegismem_cli.c
./c_core/aegismem_cli

echo "[3/5] Running C99 unit & integration tests..."
$CC $CFLAGS -o tests/test_c_core $CORE_SRCS tests/test_c_core.c
./tests/test_c_core

echo "[4/5] Running AddressSanitizer + UndefinedBehaviorSanitizer tests..."
SANITIZER_AVAILABLE=1
if printf 'int main(void) { return 0; }\n' | $CC -std=c99 -fsanitize=address,undefined -x c - -o tests/.sanitizer_probe >/dev/null 2>&1; then
    rm -f tests/.sanitizer_probe
    $CC $CFLAGS -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -o tests/test_c_core_asan $CORE_SRCS tests/test_c_core.c
    ./tests/test_c_core_asan
else
    rm -f tests/.sanitizer_probe
    case "${OSTYPE:-}" in
        msys*|cygwin*)
            echo "[SKIP] MinGW sanitizer runtimes are not installed; Linux CI remains required to run ASan/UBSan."
            SANITIZER_AVAILABLE=0
            ;;
        *)
            echo "ERROR: AddressSanitizer/UndefinedBehaviorSanitizer are required but unavailable on this host."
            exit 1
            ;;
    esac
fi

echo "[5/5] Measuring gcov line & branch coverage..."
$CC $CFLAGS -O0 -g --coverage -o tests/test_c_core_cov $CORE_SRCS tests/test_c_core.c
./tests/test_c_core_cov >/dev/null
gcov -b -c aegismem_ecc.c aegismem_sim_hal.c aegismem_journal.c aegismem_engine.c 2>&1 || gcov -b -c tests/test_c_core_cov-aegismem_*.gcda 2>&1 || true
rm -f *.gcda *.gcno *.gcov tests/*.gcda tests/*.gcno
if [ "$SANITIZER_AVAILABLE" -eq 1 ]; then
    echo "ALL C99 CHECKS PASSED (including ASan/UBSan)."
else
    echo "ALL AVAILABLE C99 CHECKS PASSED; ASan/UBSan remain a required Linux CI gate."
fi
