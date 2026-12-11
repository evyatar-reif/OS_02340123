#include "utils.h"

// Test 5: the basic kill() rule
//
// What it tests:
//   - A process can signal itself, a process with an equal rank (in both
//     directions), and a process with a lower rank (it really kills it).
//   - Signalling a higher-ranked process fails with EPERM, both for a real
//     signal and for kill(pid, 0), and the signal is not delivered.
//   - The regular errors of kill() still come first: ESRCH for a process that
//     does not exist, EINVAL for an invalid signal.
//
// How: the denied signals are SIGUSR1 with a handler that counts arrivals, so
// a broken solution fails its checks instead of killing the test.
//
// Run as: any user.

static volatile sig_atomic_t got = 0;

static void on_usr1(int) {
	got = got + 1;
}

int main() {
	int g[2] = {};
	if (pipe(g) != 0) return 0;

	signal(SIGUSR1, on_usr1);

	// A signal that a process sends to itself is delivered before kill() returns
	// (POSIX guarantees it), so `got` can be checked right away. A signal sent to
	// another process is not, so those checks use wait_for_signal() instead.
	check_eq(g, "signal self", kill(getpid(), SIGUSR1), 0);
	check_eq(g, "self signal arrived", got, 1);

	pid_t parent = getpid();

	Channel to_low;
	pid_t low = fork_with_channel(to_low);
	if (low == 0) {
		check_eq(g, "lower self", set_rank(0, 1), SYSCALL_SUCCESS);
		check_err(g, "probe a higher rank", kill(parent, 0), EPERM);
		check_err(g, "signal a higher rank", kill(parent, SIGUSR1), EPERM);
		check_err(g, "ESRCH still works", kill(dead_pid(), 0), ESRCH);
		check_err(g, "EINVAL still works", kill(parent, -1), EINVAL);

		// equal ranks can signal each other, in both directions
		Channel to_equal;
		pid_t equal = fork_with_channel(to_equal);
		if (equal == 0) {
			sync_with(to_equal);  // to_equal #1 (meets line 56): both equal-rank processes are ready
			check(g, wait_for_signal(got, 1));
			check_eq(g, "equal rank, child to parent", kill(getppid(), SIGUSR1), 0);
			exit(0);
		}
		sync_with(to_equal);  // to_equal #1 (meets line 51): both equal-rank processes are ready
		check_eq(g, "equal rank, parent to child", kill(equal, SIGUSR1), 0);
		check(g, wait_for_signal(got, 1));
		wait_ok(g, equal);

		sync_with(to_low);  // to_low #1 (meets line 64): low finished all its checks
		exit(0);
	}
	sync_with(to_low);  // to_low #1 (meets line 61): wait until low finished its checks
	check_eq(g, "the denied signal never arrived", got, 1);
	wait_ok(g, low);

	// a higher rank can really kill a lower one
	Channel to_victim;
	pid_t victim = fork_with_channel(to_victim);
	if (victim == 0) {
		alarm(5);  // don't hang the test if the kill below is wrongly denied
		set_rank(0, 0);
		sync_with(to_victim);  // to_victim #1 (meets line 79): the victim lowered itself
		while (true) {
			pause();
		}
	}
	sync_with(to_victim);  // to_victim #1 (meets line 74): wait until the victim lowered itself
	check_eq(g, "kill a lower rank", kill(victim, SIGKILL), 0);
	int status = 0;
	check_eq(g, "reap the victim", waitpid(victim, &status, 0), victim);
	check(g, WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);

	evaluate(g);
	return 0;
}
