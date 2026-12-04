/*
 * Copyright (c) 2004, Bull S.A..  All rights reserved.
 * Created by: Sebastien Decugis

 * This program is free software; you can redistribute it and/or modify it
 * under the terms of version 2 of the GNU General Public License as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it would be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

 */

/* Deliver SIGUSR1 during pthread_cond_wait() and check every return for EINTR. */

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "posixtest.h"

enum { ROUNDS = 32 };
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t condition = PTHREAD_COND_INITIALIZER;
static unsigned int completed;
static int ready[2];
static volatile sig_atomic_t signal_fd;
static sigset_t signals;

static void check(int err, const char *operation)
{
	if (err != 0) {
		fprintf(stderr, "%s failed (%d)\n", operation, err);
		exit(PTS_UNRESOLVED);
	}
}

static void acknowledge(int sig PTS_ATTRIBUTE_UNUSED)
{
	int saved_errno = errno;
	const char byte = 1;

	if (write(signal_fd, &byte, 1) != 1)
		_exit(PTS_UNRESOLVED);
	errno = saved_errno;
}

static void read_byte(int fd, const char *operation)
{
	struct pollfd pfd = {fd, POLLIN, 0};
	char byte;

	if (poll(&pfd, 1, 5000) != 1 || !(pfd.revents & POLLIN) ||
	    read(fd, &byte, 1) != 1)
		check(-1, operation);
}

static void wait_for_signals(void)
{
	const char byte = 1;

	check(pthread_sigmask(SIG_UNBLOCK, &signals, NULL), "pthread_sigmask");
	check(pthread_mutex_lock(&mutex), "pthread_mutex_lock");
	for (unsigned int round = 0; round < ROUNDS; round++) {
		if (write(ready[1], &byte, 1) != 1)
			check(-1, "write readiness");
		while (completed == round) {
			int error = pthread_cond_wait(&condition, &mutex);

			if (error == EINTR) {
				puts("pthread_cond_wait returned EINTR");
				exit(PTS_FAIL);
			}
			check(error, "pthread_cond_wait");
		}
	}
	check(pthread_mutex_unlock(&mutex), "pthread_mutex_unlock");
}

struct controller {
	int command;
	int delivery;
};

static void *deliver_signals(void *arg)
{
	const struct controller *controller = arg;
	const char byte = 1;

	for (unsigned int round = 0; round < ROUNDS; round++) {
		read_byte(ready[0], "waiter readiness");
		/* The waiter announced readiness with the mutex locked. It
		 * releases the mutex in pthread_cond_wait() before we get here. */
		check(pthread_mutex_lock(&mutex), "pthread_mutex_lock");
		if (write(controller->command, &byte, 1) != 1)
			check(-1, "request signal");
		read_byte(controller->delivery, "signal delivery");
		completed++;
		check(pthread_cond_signal(&condition), "pthread_cond_signal");
		check(pthread_mutex_unlock(&mutex), "pthread_mutex_unlock");
	}
	return NULL;
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	pthread_t thread;
	struct sigaction action = {0};
	int command[2], delivery[2], status;
	pid_t sender, waiter;
	struct controller controller;

	/* Bound the test even if a broken wait never releases the mutex. */
	if (signal(SIGALRM, SIG_DFL) == SIG_ERR)
		check(errno, "signal SIGALRM");
	check(sigemptyset(&signals), "sigemptyset");
	check(sigaddset(&signals, SIGALRM), "sigaddset SIGALRM");
	check(pthread_sigmask(SIG_UNBLOCK, &signals, NULL), "pthread_sigmask");
	alarm(30);

	check(sigemptyset(&signals), "sigemptyset");
	check(sigaddset(&signals, SIGUSR1), "sigaddset SIGUSR1");
	check(pthread_sigmask(SIG_BLOCK, &signals, NULL), "pthread_sigmask");
	check(pipe(ready), "pipe readiness");
	check(pipe(delivery), "pipe delivery");
	check(pipe(command), "pipe commands");
	signal_fd = delivery[1];
	action.sa_handler = acknowledge;
	check(sigfillset(&action.sa_mask), "sigfillset");
	check(sigaction(SIGUSR1, &action, NULL), "sigaction");
	/* Use process-directed delivery. Only the waiter unblocks SIGUSR1. */
	waiter = getpid();
	sender = fork();
	if (sender < 0)
		check(errno, "fork");
	if (sender == 0) {
		close(command[1]);
		for (unsigned int round = 0; round < ROUNDS; round++) {
			read_byte(command[0], "signal request");
			if (kill(waiter, SIGUSR1) == -1)
				_exit(PTS_UNRESOLVED);
		}
		_exit(PTS_PASS);
	}
	close(command[0]);
	controller.command = command[1];
	controller.delivery = delivery[0];
	check(pthread_create(&thread, NULL, deliver_signals, &controller),
	      "pthread_create");

	wait_for_signals();

	check(pthread_join(thread, NULL), "pthread_join");
	close(command[1]);
	if (waitpid(sender, &status, 0) != sender ||
	    !WIFEXITED(status) || WEXITSTATUS(status) != PTS_PASS)
		check(-1, "signal sender");
	alarm(0);
	puts("Test passed");
	return PTS_PASS;
}
