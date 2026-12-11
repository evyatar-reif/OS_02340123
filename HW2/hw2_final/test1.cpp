#include "utils.h"

// Test 1: hello()
//
// What it tests:
//   - The hello() system call (number 333) from section 6 exists and returns 0.
//
// How: calls syscall(333) directly, since hello() has no wrapper.
//
// Run as: any user.

int main() {
	int g[2] = {};
	if (pipe(g) != 0) return 0;

	check_eq(g, "sys_hello", syscall(333), 0);

	evaluate(g);
	return 0;
}
