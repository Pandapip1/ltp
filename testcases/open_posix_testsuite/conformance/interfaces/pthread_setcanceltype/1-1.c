/*
 * Copyright (c) 2002, Intel Corporation. All rights reserved.
 * Created by:  rolla.n.selbak REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.

 * Test pthread_setcanceltype
 * Atomically sets the cancelability type to 'type' and returns the old
 * cancelability type in the location referenced by 'oldtype'.
 * 'state' can either be PTHREAD_CANCEL_DEFERRED, or PTHREAD_CANCEL_ASYNCHRONOUS.
 *
 * Test when a thread is PTHREAD_CANCEL_ASYNCHRONOUS
 *
 * Register a cleanup handler and announce that cancellation is ready.
 * Enable asynchronous cancellation and run without cancellation points.
 * The join must report cancellation and the cleanup handler must run.
 */

#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "posixtest.h"

#define TIMEOUT 10

static sem_t ready;
static int setup_error;
static int cleanup_called;

static void cleanup(void *arg PTS_ATTRIBUTE_UNUSED)
{
	cleanup_called = 1;
}

static void timed_out(int signo PTS_ATTRIBUTE_UNUSED)
{
	_Exit(PTS_FAIL);
}

static void *worker(void *arg PTS_ATTRIBUTE_UNUSED)
{
	volatile unsigned progress = 0;

	setup_error = pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, NULL);
	if (!setup_error)
		setup_error = pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS,
						   NULL);

	pthread_cleanup_push(cleanup, NULL);
	if (sem_post(&ready) == 0 && !setup_error &&
	    pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL) == 0) {
		for (;;)
			progress++;
	}
	pthread_cleanup_pop(0);
	return (void *)PTS_UNRESOLVED;
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	pthread_t thread;
	void *result;
	int rc;

	if (sem_init(&ready, 0, 0) != 0) {
		perror("sem_init");
		return PTS_UNRESOLVED;
	}
	if (pthread_create(&thread, NULL, worker, NULL) != 0) {
		fprintf(stderr, "pthread_create failed\n");
		return PTS_UNRESOLVED;
	}

	if (signal(SIGALRM, timed_out) == SIG_ERR)
		return PTS_UNRESOLVED;
	alarm(TIMEOUT);
	do {
		rc = sem_wait(&ready);
	} while (rc != 0 && errno == EINTR);
	if (rc != 0 || setup_error) {
		fprintf(stderr, "Worker setup failed\n");
		return PTS_UNRESOLVED;
	}
	if (pthread_cancel(thread) != 0 || pthread_join(thread, &result) != 0) {
		fprintf(stderr, "Could not cancel and join worker\n");
		return PTS_UNRESOLVED;
	}

	alarm(0);
	sem_destroy(&ready);
	if (result != PTHREAD_CANCELED || !cleanup_called) {
		printf("Test FAILED: Worker was not canceled and cleaned up\n");
		return PTS_FAIL;
	}

	printf("Test PASSED\n");
	return PTS_PASS;
}
