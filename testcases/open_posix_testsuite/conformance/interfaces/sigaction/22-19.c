/*

 * Copyright (c) 2002-2003, Intel Corporation. All rights reserved.
 * Created by:  rusty.lynch REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.

  Test case for assertion #22 of the sigaction system call that verifies
  that if the SA_NODEFER flag is set for a given signal, then when the
  sa_sigaction signal-catching function is entered, then the signal that
  was caught is not added to the signal mask by raising that signal in the
  signal handler and verifying that the handler is reentered.

  Steps:
  The child installs a SIGUSR2 handler with SA_NODEFER and raises SIGUSR2.
  On the first invocation the handler raises SIGUSR2 again. Only a nested
  invocation can exit the child with PTS_PASS. The parent checks its status.
*/


#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "posixtest.h"

static volatile sig_atomic_t inside_handler;
static volatile sig_atomic_t raised_again;

static void handler(int signo PTS_ATTRIBUTE_UNUSED)
{
	if (inside_handler)
		_exit(PTS_PASS);

	inside_handler = 1;
	if (!raised_again) {
		raised_again = 1;
		raise(SIGUSR2);
	}
	inside_handler = 0;
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	if (fork() == 0) {
		/* child */

		struct sigaction act;

		act.sa_handler = handler;
		act.sa_flags = SA_NODEFER;
		sigemptyset(&act.sa_mask);
		if (sigaction(SIGUSR2, &act, 0) == -1) {
			perror("Unexpected error while attempting to "
			       "setup test pre-conditions");
			return PTS_UNRESOLVED;
		}

		if (raise(SIGUSR2) == -1) {
			perror("Unexpected error while attempting to "
			       "setup test pre-conditions");
			return PTS_UNRESOLVED;
		}

		return PTS_FAIL;
	} else {
		int s;

		/* parent */
		if (wait(&s) == -1) {
			perror("Unexpected error while setting up test "
			       "pre-conditions");
			return PTS_UNRESOLVED;
		}

		if (WIFEXITED(s) && WEXITSTATUS(s) == PTS_PASS) {
			printf("Test PASSED\n");
			return PTS_PASS;
		}
	}

	printf("Test FAILED\n");
	return PTS_FAIL;
}
