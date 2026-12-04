/*

 * Copyright (c) 2002-2003, Intel Corporation. All rights reserved.
 * Created by:  rusty.lynch REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.

  Test case for assertion #4 of the sigaction system call that shows
  that attempting to add SIGKILL can not be added to the signal mask
  for a signal handler.

  The child raises SIGKILL in the handler. The parent must observe
  termination by that exact signal.
*/

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "posixtest.h"

static void handler(int signo PTS_ATTRIBUTE_UNUSED)
{
	if (raise(SIGKILL) != 0)
		_exit(PTS_UNRESOLVED);
	_exit(PTS_FAIL);
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	pid_t child = fork();
	int status;
	pid_t waited;

	if (child == -1) {
		perror("fork");
		return PTS_UNRESOLVED;
	}
	if (child == 0) {
		struct sigaction act = {0};
		sigset_t trigger;

		act.sa_handler = handler;
		if (sigemptyset(&act.sa_mask) != 0 ||
		    sigaddset(&act.sa_mask, SIGKILL) != 0 ||
		    sigaction(SIGVTALRM, &act, NULL) != 0 ||
		    sigemptyset(&trigger) != 0 ||
		    sigaddset(&trigger, SIGVTALRM) != 0 ||
		    sigprocmask(SIG_UNBLOCK, &trigger, NULL) != 0 ||
		    raise(SIGVTALRM) != 0)
			_exit(PTS_UNRESOLVED);
		_exit(PTS_FAIL);
	}

	do {
		waited = waitpid(child, &status, 0);
	} while (waited == -1 && errno == EINTR);
	if (waited != child) {
		perror("waitpid");
		return PTS_UNRESOLVED;
	}
	if (WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL) {
		puts("Test PASSED");
		return PTS_PASS;
	}
	if (WIFEXITED(status) && WEXITSTATUS(status) == PTS_UNRESOLVED) {
		fputs("The child could not set up or raise the signal\n", stderr);
		return PTS_UNRESOLVED;
	}
	fprintf(stderr, "Expected the child to terminate from SIGKILL, status %#x\n",
	        status);
	return PTS_FAIL;
}
