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

	act.sa_handler = handler;
	if (sigemptyset(&blocked) != 0 ||
	    sigaddset(&blocked, SIGVTALRM) != 0 ||
	    sigprocmask(SIG_BLOCK, &blocked, NULL) != 0 ||
	    sigfillset(&wait_mask) != 0 ||
	    sigdelset(&wait_mask, SIGVTALRM) != 0 ||
	    sigemptyset(&act.sa_mask) != 0 ||
	    sigaction(SIGVTALRM, &act, NULL) != 0 ||
	    raise(SIGVTALRM) != 0 ||
	    sigpending(&pending) != 0) {
		perror("queue SIGVTALRM");
		return PTS_UNRESOLVED;
	}
	if (sigismember(&pending, SIGVTALRM) != 1) {
		fputs("The first SIGVTALRM was lost\n", stderr);
		return PTS_FAIL;
	}

	sigsuspend(&wait_mask);
	if (raise_failed) {
		fputs("The handler could not raise SIGVTALRM\n", stderr);
		return PTS_UNRESOLVED;
	}
	if (reentered || phase < 2) {
		fputs("SIGVTALRM did not run as a non-reentrant handler\n", stderr);
		return PTS_FAIL;
	}
	/* sigsuspend restored the blocked mask. The second delivery either
	 * ran already or must still be pending. */
	if (phase == 2) {
		if (sigpending(&pending) != 0) {
			perror("sigpending");
			return PTS_UNRESOLVED;
		}
		if (sigismember(&pending, SIGVTALRM) != 1) {
			fputs("The second SIGVTALRM was lost\n", stderr);
			return PTS_FAIL;
		}
		sigsuspend(&wait_mask);
	}
	if (phase != 3) {
		fputs("The deferred SIGVTALRM was not delivered\n", stderr);
		return PTS_FAIL;
	}

	puts("Test PASSED");
	return PTS_PASS;
}
