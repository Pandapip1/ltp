/*
 * Copyright (c) 2002-2003, Intel Corporation. All rights reserved.
 * Created by:  rusty.lynch REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.

  Verify that raising the current signal inside its handler defers the
  second delivery until the handler returns.
*/

#include <signal.h>
#include <stdio.h>
#include "posixtest.h"

static volatile sig_atomic_t phase;
static volatile sig_atomic_t reentered;
static volatile sig_atomic_t raise_failed;

static void handler(int signo)
{
	switch (phase) {
	case 0:
		phase = 1;
		if (raise(signo) != 0)
			raise_failed = 1;
		phase = 2;
		break;
	case 1:
		reentered = 1;
		break;
	case 2:
		phase = 3;
		break;
	}
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	struct sigaction act = {0};
	sigset_t blocked, wait_mask, pending;

	sigemptyset(&blocked);
	sigaddset(&blocked, SIGTERM);
	if (sigprocmask(SIG_BLOCK, &blocked, &wait_mask) != 0) {
		perror("sigprocmask");
		return PTS_UNRESOLVED;
	}
	sigdelset(&wait_mask, SIGTERM);

	act.sa_handler = handler;
	sigemptyset(&act.sa_mask);
	if (sigaction(SIGTERM, &act, NULL) != 0 || raise(SIGTERM) != 0) {
		perror("queue SIGTERM");
		return PTS_UNRESOLVED;
	}

	sigsuspend(&wait_mask);
	if (raise_failed) {
		fputs("The handler could not raise SIGTERM\n", stderr);
		return PTS_UNRESOLVED;
	}
	if (reentered || phase < 2) {
		fputs("SIGTERM did not run as a non-reentrant handler\n", stderr);
		return PTS_FAIL;
	}
	/* sigsuspend restored the blocked mask. The second delivery either
	 * ran already or must still be pending. */
	if (phase == 2) {
		if (sigpending(&pending) != 0) {
			perror("sigpending");
			return PTS_UNRESOLVED;
		}
		if (sigismember(&pending, SIGTERM) != 1) {
			fputs("The second SIGTERM was lost\n", stderr);
			return PTS_FAIL;
		}
		sigsuspend(&wait_mask);
	}
	if (phase != 3) {
		fputs("The deferred SIGTERM was not delivered\n", stderr);
		return PTS_FAIL;
	}

	puts("Test PASSED");
	return PTS_PASS;
}
