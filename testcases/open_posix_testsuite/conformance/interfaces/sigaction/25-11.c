/*
 * Copyright (c) 2002-2003, Intel Corporation. All rights reserved.
 * Created by:  rusty.lynch REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.

  Asserts that entering a SIGQUIT handler without SA_NODEFER blocks
  SIGQUIT until the handler returns. A second raise must become pending
  during the first handler and be delivered without nested entry.
*/

#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "posixtest.h"

static volatile sig_atomic_t inside_handler;
static volatile sig_atomic_t raised_again;
static volatile sig_atomic_t delivered_again;

static void handler(int signo PTS_ATTRIBUTE_UNUSED)
{
	sigset_t pending;

	if (inside_handler)
		_exit(PTS_FAIL);

	if (raised_again) {
		delivered_again = 1;
		return;
	}

	inside_handler = 1;
	raised_again = 1;
	if (raise(SIGQUIT) != 0 || sigpending(&pending) == -1)
		_exit(PTS_UNRESOLVED);
	if (sigismember(&pending, SIGQUIT) != 1)
		_exit(PTS_FAIL);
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
		sigset_t mask;

		if (sigfillset(&mask) == -1 || sigdelset(&mask, SIGQUIT) == -1 ||
		    sigprocmask(SIG_SETMASK, &mask, NULL) == -1)
			return PTS_UNRESOLVED;

		act.sa_handler = handler;
		act.sa_flags = 0;
		if (sigemptyset(&act.sa_mask) == -1 || sigaction(SIGQUIT, &act, 0) == -1) {
			perror("Unexpected error while attempting to "
			       "setup test pre-conditions");
			return PTS_UNRESOLVED;
		}

		if (raise(SIGQUIT) != 0) {
			perror("Unexpected error while attempting to "
			       "setup test pre-conditions");
			return PTS_UNRESOLVED;
		}

		/* SIGQUIT is the only pending signal this mask can unblock.
		 * POSIX requires delivery before sigprocmask returns if it
		 * has not already been delivered after the first handler. */
		if (sigprocmask(SIG_SETMASK, &mask, NULL) == -1)
			return PTS_UNRESOLVED;
		return delivered_again ? PTS_PASS : PTS_FAIL;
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
