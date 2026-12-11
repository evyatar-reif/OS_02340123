#include "utils.h"

// Test 2: basic set_rank() and get_rank()
//
// What it tests:
//   - Every process starts with rank 3: the test itself and init.
//   - get_rank() works both with pid 0 (the calling process) and with the
//     process's own pid.
//   - set_rank() can set every rank from 3 down to 0, and get_rank() reads back
//     the new value.
//   - Root can raise its own rank again, by pid and by 0.
//
// How: one process sets and reads its own rank.
//
// Run as: root (sudo). Raising its own rank is allowed only for root.

int main() {
	if (geteuid() != 0) {
		std::cout << "test2 must run as root" << std::endl;
		return 0;
	}

	int g[2] = {};
	if (pipe(g) != 0) return 0;

	check_eq(g, "default rank, pid 0", get_rank(0), 3);
	check_eq(g, "default rank, own pid", get_rank(getpid()), 3);
	check_eq(g, "default rank of init", get_rank(1), 3);

	for (int rank = 3; rank >= 0; rank--) {
		check_eq(g, "set_rank(0, rank)", set_rank(0, rank), SYSCALL_SUCCESS);
		check_eq(g, "get_rank(0)", get_rank(0), rank);
		check_eq(g, "get_rank(own pid)", get_rank(getpid()), rank);
	}

	check_eq(g, "root raises itself by pid", set_rank(getpid(), 2), SYSCALL_SUCCESS);
	check_eq(g, "rank after raising by pid", get_rank(0), 2);
	check_eq(g, "root raises itself by 0", set_rank(0, 3), SYSCALL_SUCCESS);
	check_eq(g, "rank after raising by 0", get_rank(0), 3);

	evaluate(g);
	return 0;
}
