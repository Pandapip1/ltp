/*
 * Copyright (c) 2002, Intel Corporation. All rights reserved.
 * Created by:  salwan.searty REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.

 This program verifies that the pthread_kill() function requests from the
 kernel to deliver a specified signal to a specified thread.

 Block the signal in both threads before sending it. It must not become
 pending in the caller. Let the target unblock it atomically and verify
 that its handler runs before joining it.
 */

#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "posixtest.h"

#define SIGTOTEST SIGABRT
#define WATCHDOG_MESSAGE "Test FAILED: Watchdog expired before signal delivery completed\n"

static sem_t start;
static volatile sig_atomic_t handled;

static void handler(int signo PTS_ATTRIBUTE_UNUSED)
{
	handled = 1;
}

static void timed_out(int signo PTS_ATTRIBUTE_UNUSED)
{
	(void)write(STDERR_FILENO, WATCHDOG_MESSAGE, sizeof WATCHDOG_MESSAGE - 1);
	_Exit(PTS_FAIL);
}

static void *receive_signal(void *arg)
{
	const sigset_t *mask = arg;
	int rc;

	do {
		rc = sem_wait(&start);
	} while (rc != 0 && errno == EINTR);
	if (rc != 0)
		return (void *)PTS_UNRESOLVED;

	while (!handled) {
		if (sigsuspend(mask) != -1 || errno != EINTR)
			return (void *)PTS_UNRESOLVED;
	}

	return NULL;
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	struct sigaction act = { 0 };
	sigset_t blocked, running, pending;
	pthread_t thread;
	void *result;

	sigemptyset(&blocked);
	sigaddset(&blocked, SIGTOTEST);
	if (pthread_sigmask(SIG_BLOCK, &blocked, &running) != 0)
		return PTS_UNRESOLVED;
	sigdelset(&running, SIGTOTEST);

	act.sa_handler = handler;
	sigemptyset(&act.sa_mask);
	if (sigaction(SIGTOTEST, &act, NULL) != 0 ||
	    signal(SIGALRM, timed_out) == SIG_ERR ||
	    sem_init(&start, 0, 0) != 0)
		return PTS_UNRESOLVED;

	if (pthread_create(&thread, NULL, receive_signal, &running) != 0)
		return PTS_UNRESOLVED;
	alarm(10);
	if (pthread_kill(thread, SIGTOTEST) != 0) {
		printf("Test FAILED: Could not send signal to target thread\n");
		return PTS_FAIL;
	}
	if (sigpending(&pending) != 0)
		return PTS_UNRESOLVED;
	if (sigismember(&pending, SIGTOTEST) != 0) {
		printf("Test FAILED: Signal was pending in the caller\n");
		return PTS_FAIL;
	}
	if (sem_post(&start) != 0 || pthread_join(thread, &result) != 0)
		return PTS_UNRESOLVED;
	alarm(0);
	sem_destroy(&start);
	if (result)
		return PTS_UNRESOLVED;

	printf("Test PASSED\n");
	return PTS_PASS;
}
