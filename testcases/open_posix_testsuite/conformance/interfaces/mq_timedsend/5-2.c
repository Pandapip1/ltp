/*
 * Copyright (c) 2003, Intel Corporation. All rights reserved.
 * Created by:  julie.n.fleischer REMOVE-THIS AT intel DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.
 */

/* A timed send to a full blocking queue must report EINTR when signaled. */

#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "posixtest.h"

static void handle_signal(int signo PTS_ATTRIBUTE_UNUSED)
{
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	char name[50], ready;
	struct mq_attr attr = {.mq_maxmsg = 1, .mq_msgsize = 1};
	struct sigaction action = {.sa_handler = handle_signal};
	const struct timespec interval = {0, 20000000};
	int syncfd[2], status, result = PTS_UNRESOLVED;
	pid_t child, waited;
	mqd_t queue;

	snprintf(name, sizeof(name), "/mq_timedsend_5-2_%ld", (long)getpid());
	queue = mq_open(name, O_CREAT | O_EXCL | O_RDWR, 0600, &attr);
	if (queue == (mqd_t)-1) {
		perror("mq_open");
		return PTS_UNRESOLVED;
	}
	sigemptyset(&action.sa_mask);
	if (mq_send(queue, "a", 1, 0) || sigaction(SIGABRT, &action, NULL) ||
	    pipe(syncfd)) {
		perror("prepare full queue and ready pipe");
		goto cleanup;
	}
	child = fork();
	if (child == 0) {
		struct timespec deadline;

		close(syncfd[0]);
		if (clock_gettime(CLOCK_REALTIME, &deadline) ||
		    write(syncfd[1], "r", 1) != 1)
			_exit(PTS_UNRESOLVED);
		close(syncfd[1]);
		deadline.tv_sec += 10;
		if (mq_timedsend(queue, "b", 1, 0, &deadline) == -1 &&
		    errno == EINTR)
			_exit(PTS_PASS);
		_exit(PTS_FAIL);
	}
	close(syncfd[1]);
	if (child < 0) {
		perror("fork");
		close(syncfd[0]);
		goto cleanup;
	}
	{
		struct pollfd pfd = {.fd = syncfd[0], .events = POLLIN};
		int is_ready = poll(&pfd, 1, 10000) == 1 &&
			read(syncfd[0], &ready, 1) == 1;

		close(syncfd[0]);
		if (!is_ready) {
			printf("Child did not reach the send attempt\n");
			goto reap;
		}
	}

	/* The ready byte precedes the send. Repeat the signal so a delivery
	 * during that short interval cannot leave the child waiting. */
	for (int i = 0; i < 500; i++) {
		waited = waitpid(child, &status, WNOHANG);
		if (waited == child) {
			result = WIFEXITED(status) ? WEXITSTATUS(status) : PTS_FAIL;
			goto cleanup;
		}
		if (waited < 0 && errno != EINTR)
			goto reap;
		if (kill(child, SIGABRT) == -1 && errno != ESRCH)
			goto reap;
		nanosleep(&interval, NULL);
	}
	printf("Child did not report interruption of mq_timedsend\n");
	result = PTS_FAIL;
reap:
	kill(child, SIGKILL);
	while (waitpid(child, &status, 0) == -1 && errno == EINTR)
		;
cleanup:
	mq_close(queue);
	mq_unlink(name);
	if (result == PTS_PASS)
		printf("Test PASSED\n");
	return result;
}
