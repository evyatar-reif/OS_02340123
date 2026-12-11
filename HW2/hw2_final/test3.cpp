#include "utils.h"

// Test 3: count_subtree_rank() and zombies
//
// What it tests:
//   - count_subtree_rank() counts the root of the subtree and all of its
//     descendants whose rank is at least min_rank, for every min_rank 0-3,
//     on this tree:
//
//       test (3)
//       |-- a (2)
//       |   `-- c (0)
//       `-- b (1)
//
//   - A zombie (a process that exited and was not reaped yet) is not counted,
//     both when it is inside the subtree and when it is the root of the
//     subtree (then the call returns 0, not ESRCH).
//   - After a zombie is reaped, its pid no longer exists (ESRCH).
//
// How: builds the tree with channels, checks the counts, then lets b and c
// exit and uses waitid(WNOWAIT) to wait until each is a zombie without
// reaping it.
//
// Run as: any user.

// blocks until `pid` has exited, without reaping it, so it stays a zombie
static bool wait_zombie(pid_t pid) {
	siginfo_t info;
	info.si_pid = 0;
	return waitid(P_PID, pid, &info, WEXITED | WNOWAIT) == 0 && info.si_pid == pid;
}

int main() {
	int g[2] = {};
	if (pipe(g) != 0) return 0;

	int pid_pipe[2] = {};
	if (pipe(pid_pipe) != 0) return 0;

	Channel to_a;
	pid_t a = fork_with_channel(to_a);
	if (a == 0) {
		set_rank(0, 2);
		Channel to_c;
		pid_t c = fork_with_channel(to_c);
		if (c == 0) {
			set_rank(0, 0);
			sync_with(to_c);  // to_c #1 (meets line 52): c set its rank
			sync_with(to_c);  // to_c #2 (meets line 58): wait until a releases c
			exit(0);
		}
		sync_with(to_c);  // to_c #1 (meets line 48): wait until c set its rank
		if (write(pid_pipe[1], &c, sizeof(c)) != sizeof(c)) {
			check(g, false);
		}
		sync_with(to_a);  // to_a #1 (meets line 81): a and c are ready
		sync_with(to_a);  // to_a #2 (meets line 114): wait until the root finished its first checks
		sync_with(to_c);  // to_c #2 (meets line 49): release c, which exits
		check(g, wait_zombie(c));
		sync_with(to_a);  // to_a #3 (meets line 115): c is a zombie
		sync_with(to_a);  // to_a #4 (meets line 119): wait until the root finished its zombie checks
		wait_ok(g, c);
		sync_with(to_a);  // to_a #5 (meets line 121): c was reaped
		sync_with(to_a);  // to_a #6 (meets line 124): wait until the root finished its last check
		exit(0);
	}

	Channel to_b;
	pid_t b = fork_with_channel(to_b);
	if (b == 0) {
		set_rank(0, 1);
		sync_with(to_b);  // to_b #1 (meets line 82): b set its rank
		sync_with(to_b);  // to_b #2 (meets line 103): wait until the root releases b
		exit(0);
	}

	pid_t c = -1;
	if (read(pid_pipe[0], &c, sizeof(c)) != sizeof(c)) {
		check(g, false);
	}
	sync_with(to_a);  // to_a #1 (meets line 56): wait until a and c are ready
	sync_with(to_b);  // to_b #1 (meets line 72): wait until b is ready

	check_eq(g, "root, min 0", count_subtree_rank(0, 0), 4);
	check_eq(g, "root, min 1", count_subtree_rank(0, 1), 3);
	check_eq(g, "root, min 2", count_subtree_rank(0, 2), 2);
	check_eq(g, "root, min 3", count_subtree_rank(0, 3), 1);
	check_eq(g, "root by pid, min 0", count_subtree_rank(getpid(), 0), 4);

	check_eq(g, "a, min 0", count_subtree_rank(a, 0), 2);
	check_eq(g, "a, min 1", count_subtree_rank(a, 1), 1);
	check_eq(g, "a, min 2", count_subtree_rank(a, 2), 1);
	check_eq(g, "a, min 3", count_subtree_rank(a, 3), 0);

	check_eq(g, "b, min 0", count_subtree_rank(b, 0), 1);
	check_eq(g, "b, min 1", count_subtree_rank(b, 1), 1);
	check_eq(g, "b, min 2", count_subtree_rank(b, 2), 0);

	check_eq(g, "leaf c, min 0", count_subtree_rank(c, 0), 1);
	check_eq(g, "leaf c, min 1", count_subtree_rank(c, 1), 0);

	// b exits, and stays a zombie until the root reaps it
	sync_with(to_b);  // to_b #2 (meets line 73): release b, which exits
	check(g, wait_zombie(b));
	check_eq(g, "zombie b is not counted, min 0", count_subtree_rank(0, 0), 3);
	check_eq(g, "zombie b is not counted, min 1", count_subtree_rank(0, 1), 2);
	check_eq(g, "zombie b as the root of the subtree", count_subtree_rank(b, 0), 0);
	check_eq(g, "zombie b as the root, min 1", count_subtree_rank(b, 1), 0);
	wait_ok(g, b);
	check_err(g, "reaped b no longer exists", count_subtree_rank(b, 0), ESRCH);
	check_eq(g, "same count after b was reaped", count_subtree_rank(0, 0), 3);

	// c exits under a, and stays a zombie until a reaps it
	sync_with(to_a);  // to_a #2 (meets line 57): first checks done, let a release c
	sync_with(to_a);  // to_a #3 (meets line 60): wait until c is a zombie
	check_eq(g, "zombie c is not counted under a", count_subtree_rank(a, 0), 1);
	check_eq(g, "zombie c is not counted under root", count_subtree_rank(0, 0), 2);
	check_eq(g, "zombie c as the root of the subtree", count_subtree_rank(c, 0), 0);
	sync_with(to_a);  // to_a #4 (meets line 61): zombie checks done, let a reap c

	sync_with(to_a);  // to_a #5 (meets line 63): wait until c was reaped
	check_eq(g, "a after c was reaped, min 0", count_subtree_rank(a, 0), 1);
	check_eq(g, "root after b and c were reaped", count_subtree_rank(0, 0), 2);
	sync_with(to_a);  // to_a #6 (meets line 64): done, let a exit
	wait_ok(g, a);

	evaluate(g);
	return 0;
}
