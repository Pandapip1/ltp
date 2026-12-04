/*
 * Copyright (c) 2002, Intel Corporation. All rights reserved.
 * Created by:  julie.n.fleischer REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.

 * Test that timers are disarmed and deleted by an exec.
 *
 * Steps:
 * 1.  Set up a timer
 * 2.  Exec the same test executable in its observation mode.
 * 3.  The new image waits past the original expiry with SIGALRM unblocked.
 *     An inherited timer terminates the process and fails the test.
 *
 * For this test, signal SIGTOTEST will be used, clock CLOCK_REALTIME
 * will be used.
 */

#include <errno.h>
#include <time.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include "posixtest.h"

#define SIGTOTEST SIGALRM
#define TIMERSEC 2
#define OBSERVE_ARG "observe-timer-after-exec"

int test_main(int argc, char **argv)
{
	struct sigevent ev = {0};
	struct sigaction act = {0};
	sigset_t signals;
	timer_t tid;
	struct itimerspec its = {0};

	if (argc == 2 && strcmp(argv[1], OBSERVE_ARG) == 0) {
		struct timespec remaining = {TIMERSEC + 1, 0};

		while (nanosleep(&remaining, &remaining) == -1) {
			if (errno == EINTR)
				continue;
			perror("nanosleep after exec");
			return PTS_UNRESOLVED;
		}
		printf("Test PASSED\n");
		return PTS_PASS;
	}

	act.sa_handler = SIG_DFL;
	if (sigemptyset(&act.sa_mask) == -1 ||
	    sigaction(SIGTOTEST, &act, NULL) == -1 ||
	    sigemptyset(&signals) == -1 ||
	    sigaddset(&signals, SIGTOTEST) == -1 ||
	    sigprocmask(SIG_UNBLOCK, &signals, NULL) == -1) {
		perror("Prepare the timer signal");
		return PTS_UNRESOLVED;
	}

	ev.sigev_notify = SIGEV_SIGNAL;
	ev.sigev_signo = SIGTOTEST;
	its.it_value.tv_sec = TIMERSEC;
	if (timer_create(CLOCK_REALTIME, &ev, &tid) == -1) {
		perror("timer_create");
		return PTS_UNRESOLVED;
	}
	if (timer_settime(tid, 0, &its, NULL) == -1) {
		perror("timer_settime");
		return PTS_UNRESOLVED;
	}

	execlp(argv[0], argv[0], OBSERVE_ARG, (char *)NULL);
	perror("execlp");
	return PTS_FAIL;
}
