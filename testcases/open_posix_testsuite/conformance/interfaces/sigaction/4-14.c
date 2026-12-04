/*

 * Copyright (c) 2002-2003, Intel Corporation. All rights reserved.
 * Created by:  rusty.lynch REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.

  Asserts that SIGKILL does not enter the signal mask while a SIGTSTP
  handler runs, even if the handler's sa_mask includes SIGKILL. The
  parent checks that raising SIGKILL in the handler kills the child.
*/

#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "posixtest.h"

static void handler(int signo PTS_ATTRIBUTE_UNUSED)
{
	sigset_t mask;
	int blocked;

	if (sigprocmask(SIG_SETMASK, NULL, &mask) == -1)
		_exit(PTS_UNRESOLVED);
	blocked = sigismember(&mask, SIGKILL);
	if (blocked < 0)
		_exit(PTS_UNRESOLVED);
	if (blocked)
		_exit(PTS_FAIL);
	if (raise(SIGKILL) != 0)
		_exit(PTS_UNRESOLVED);
	_exit(PTS_FAIL);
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

		if (sigfillset(&mask) == -1 || sigdelset(&mask, SIGTSTP) == -1 ||
		    sigprocmask(SIG_SETMASK, &mask, NULL) == -1)
			return PTS_UNRESOLVED;

		act.sa_handler = handler;
		act.sa_flags = 0;
		if (sigemptyset(&act.sa_mask) == -1 ||
		    sigaddset(&act.sa_mask, SIGKILL) == -1 ||
		    sigaction(SIGTSTP, &act, 0) == -1) {
			perror("Unexpected error while attempting to "
			       "setup test pre-conditions");
			return PTS_UNRESOLVED;
		}

		if (raise(SIGTSTP) != 0) {
			perror("Unexpected error while attempting to "
			       "setup test pre-conditions");
			return PTS_UNRESOLVED;
		}

		return PTS_FAIL;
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

		if (WIFSIGNALED(s) && WTERMSIG(s) == SIGKILL) {
			printf("Test PASSED\n");
			return PTS_PASS;
		}
	}

	printf("Test FAILED\n");
	return PTS_FAIL;
}
