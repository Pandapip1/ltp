/*
 * Copyright (c) 2002-2003, Intel Corporation. All rights reserved.
 * Created by:  rusty.lynch REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.

  Test case for assertion #25 of the sigaction system call that verifies
  that when the sa_handler signal-catching function is entered, then
  the signal that was caught is added to the signal mask by raising that
  signal in the signal handler and verifying that the handler is not
  reentered.

  Raise SIGTRAP again from its handler and verify that the second
  delivery happens after the first handler returns.
*/

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include "posixtest.h"

static volatile sig_atomic_t inside_handler;
static volatile sig_atomic_t handler_count;

static void handler(int signo PTS_ATTRIBUTE_UNUSED)
{
	if (inside_handler || handler_count == 2)
		_Exit(PTS_FAIL);

	inside_handler = 1;
	handler_count = handler_count + 1;
	if (handler_count == 1 && raise(SIGTRAP) != 0)
		_Exit(PTS_UNRESOLVED);
	inside_handler = 0;
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	pid_t child = fork();

	if (child < 0) {
		perror("fork");
		return PTS_UNRESOLVED;
	}
	if (child == 0) {
		/* child */

		struct sigaction act;

		act.sa_handler = handler;
		act.sa_flags = 0;
		sigemptyset(&act.sa_mask);
		if (sigaction(SIGTRAP, &act, 0) == -1) {
			perror("Unexpected error while attempting to "
			       "setup test pre-conditions");
			return PTS_UNRESOLVED;
		}

		if (raise(SIGTRAP) == -1) {
			perror("Unexpected error while attempting to "
			       "setup test pre-conditions");
			return PTS_UNRESOLVED;
		}

		if (handler_count != 2)
			return PTS_FAIL;

		return PTS_PASS;
	} else {
		int s;

		/* parent */
		if (waitpid(child, &s, 0) == -1) {
			perror("Unexpected error while setting up test "
			       "pre-conditions");
			return PTS_UNRESOLVED;
		}

		if (WIFEXITED(s) && WEXITSTATUS(s) == PTS_UNRESOLVED)
			return PTS_UNRESOLVED;

		if (WIFEXITED(s) && WEXITSTATUS(s) == PTS_PASS) {
			printf("Test PASSED\n");
			return PTS_PASS;
		}
	}

	printf("Test FAILED\n");
	return PTS_FAIL;
}
