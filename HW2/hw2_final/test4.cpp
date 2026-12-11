#include "utils.h"

// Test 4: basic get_nearest_superior()
//
// What it tests:
//   - A process with rank 3 has no superior (ESRCH).
//   - A process finds its direct parent when the parent has a higher rank.
//   - Ancestors with a lower or an equal rank are skipped. On this chain,
//     d skips c (lower) and b (equal) and finds a:
//
//       a (3) -> b (1) -> c (0) -> d (1)
//
//   - After a lowers itself, it finds its own parent.
//
// How: builds the chain with fork(). d is forked while c still has rank 1,
// so d inherits rank 1, and only then c lowers itself to 0.
//
// Run as: any user.

int main() {
	int g[2] = {};
	if (pipe(g) != 0) return 0;

	pid_t a = getpid();

	check_err(g, "a at top rank has no superior", get_nearest_superior(), ESRCH);

	pid_t b = fork();
	if (b == 0) {
		b = getpid();
		set_rank(0, 1);

		pid_t c = fork();
		if (c == 0) {
			Channel to_d;
			pid_t d = fork_with_channel(to_d);
			if (d == 0) {
				sync_with(to_d);  // to_d #1 (meets line 43): wait until c lowered itself
				check_eq(g, "d skips lower and equal ranks", get_nearest_superior(), a);
				exit(0);
			}
			set_rank(0, 0);
			sync_with(to_d);  // to_d #1 (meets line 38): c lowered itself
			check_eq(g, "c finds b", get_nearest_superior(), b);
			wait_ok(g, d);
			exit(0);
		}
		check_eq(g, "b finds a", get_nearest_superior(), a);
		wait_ok(g, c);
		exit(0);
	}
	wait_ok(g, b);

	check_eq(g, "a lowers itself", set_rank(0, 2), SYSCALL_SUCCESS);
	check_eq(g, "a finds its own parent", get_nearest_superior(), getppid());

	evaluate(g);
	return 0;
}
