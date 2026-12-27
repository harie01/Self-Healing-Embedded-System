CC      := gcc
CFLAGS  := -std=c99 -O2 -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion -Ic_core/include
LDFLAGS :=

CORE_SRCS := c_core/src/aegismem_ecc.c \
             c_core/src/aegismem_sim_hal.c \
             c_core/src/aegismem_journal.c \
             c_core/src/aegismem_engine.c

CLI_SRC   := c_core/src/aegismem_cli.c
TEST_SRC  := tests/test_c_core.c

.PHONY: all shared test asan coverage analyze clean

all: shared c_core/aegismem_cli

c_core/aegismem_cli: $(CORE_SRCS) $(CLI_SRC)
	$(CC) $(CFLAGS) -DAEGIS_BUILD_CLI -o $@ $(CORE_SRCS) $(CLI_SRC) $(LDFLAGS)

shared: c_core/libaegismem.so

c_core/libaegismem.so: $(CORE_SRCS) $(CLI_SRC)
	$(CC) $(CFLAGS) -fPIC -shared -o $@ $(CORE_SRCS) $(CLI_SRC) $(LDFLAGS)

test: $(CORE_SRCS) $(TEST_SRC)
	$(CC) $(CFLAGS) -o tests/test_c_core $(CORE_SRCS) $(TEST_SRC) $(LDFLAGS)
	./tests/test_c_core

asan: $(CORE_SRCS) $(TEST_SRC)
	$(CC) $(CFLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -o tests/test_c_core_asan $(CORE_SRCS) $(TEST_SRC)
	./tests/test_c_core_asan

coverage: $(CORE_SRCS) $(TEST_SRC)
	$(CC) $(CFLAGS) -O0 -g --coverage -o tests/test_c_core_cov $(CORE_SRCS) $(TEST_SRC)
	./tests/test_c_core_cov
	gcov -b -c tests/test_c_core_cov-aegismem_*.gcda 2>&1 || gcov -b -c aegismem_ecc.c aegismem_sim_hal.c aegismem_journal.c aegismem_engine.c

analyze:
	$(CC) $(CFLAGS) -fsyntax-only $(CORE_SRCS) $(CLI_SRC) $(TEST_SRC)
	@if command -v cppcheck >/dev/null 2>&1; then \
		cppcheck --enable=warning,style,performance,portability --std=c99 -Ic_core/include c_core/src tests/test_c_core.c; \
	else \
		echo "cppcheck not installed; strict gcc -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion syntax check passed."; \
	fi

clean:
	rm -f c_core/aegismem_cli c_core/libaegismem.so tests/test_c_core tests/test_c_core_asan tests/test_c_core_cov *.gcda *.gcno *.gcov tests/*.gcda tests/*.gcno
