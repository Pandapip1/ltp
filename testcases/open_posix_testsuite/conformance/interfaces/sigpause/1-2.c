/*
 * Copyright (c) 2003, Intel Corporation. All rights reserved.
 * Created by:  salwan.searty REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.
 */

/* sigpause must wait for delivery and return -1 with errno set to EINTR. */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <time.h>
#include "posixtest.h"

#define SIGTOTEST SIGABRT
#define READY_TIMEOUT 10
#define QUIET_INTERVAL 1
#define DELIVERY_TIMEOUT 10

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int ready;
static int completed;
static volatile sig_atomic_t handled;
static int pause_result;
static int pause_errno;

static void handler(int sig PTS_ATTRIBUTE_UNUSED)
{
	handled = 1;
}

static void *wait_for_signal(void *arg PTS_ATTRIBUTE_UNUSED)
{
	int ret, error;

	pthread_mutex_lock(&lock);
	ready = 1;
	pthread_cond_signal(&changed);
	pthread_mutex_unlock(&lock);

	ret = sigpause(SIGTOTEST);
	error = errno;

	pthread_mutex_lock(&lock);
	pause_result = ret;
	pause_errno = error;
	completed = 1;
	pthread_cond_signal(&changed);
	pthread_mutex_unlock(&lock);
	return NULL;
}

static int wait_at_most(const int *flag, time_t seconds)
{
	struct timespec deadline;
	int ret;

	if (clock_gettime(CLOCK_REALTIME, &deadline))
		return errno;
	deadline.tv_sec += seconds;
	ret = pthread_mutex_lock(&lock);
	if (ret)
		return ret;
	while (!*flag && !ret)
		ret = pthread_cond_timedwait(&changed, &lock, &deadline);
	if (*flag)
		ret = 0;
	pthread_mutex_unlock(&lock);
	return ret;
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	struct sigaction act = { 0 };
	sigset_t mask;
	pthread_t thread;
	int ret;

	/* The worker inherits the blocked signal. A delivery immediately
	 * after readiness remains pending until sigpause unblocks it. */
	sigemptyset(&mask);
	sigaddset(&mask, SIGTOTEST);
	sigemptyset(&act.sa_mask);
	act.sa_handler = handler;
	if (pthread_sigmask(SIG_BLOCK, &mask, NULL) ||
	    sigaction(SIGTOTEST, &act, NULL) ||
	    pthread_create(&thread, NULL, wait_for_signal, NULL)) {
		printf("Test UNRESOLVED: could not set up the signal test\n");
		return PTS_UNRESOLVED;
	}

	if (wait_at_most(&ready, READY_TIMEOUT)) {
		printf("Test UNRESOLVED: worker did not become ready\n");
		return PTS_UNRESOLVED;
	}
	ret = wait_at_most(&completed, QUIET_INTERVAL);
	if (!ret) {
		printf("Test FAILED: sigpause returned before a signal was sent\n");
		return PTS_FAIL;
	}
	if (ret != ETIMEDOUT || pthread_kill(thread, SIGTOTEST)) {
		printf("Test UNRESOLVED: could not send the signal\n");
		return PTS_UNRESOLVED;
	}
	ret = wait_at_most(&completed, DELIVERY_TIMEOUT);
	if (ret) {
		if (ret == ETIMEDOUT) {
			printf("Test FAILED: sigpause did not return after the signal was sent\n");
			return PTS_FAIL;
		}
		printf("Test UNRESOLVED: could not wait for sigpause to return\n");
		return PTS_UNRESOLVED;
	}
	if (pthread_join(thread, NULL)) {
		printf("Test UNRESOLVED: could not join the worker\n");
		return PTS_UNRESOLVED;
	}

	if (!handled || pause_result != -1 || pause_errno != EINTR) {
		printf("Test FAILED: handler=%d sigpause=%d errno=%d (expected EINTR)\n",
		       (int)handled, pause_result, pause_errno);
		return PTS_FAIL;
	}

	printf("Test PASSED\n");
	return PTS_PASS;
}
