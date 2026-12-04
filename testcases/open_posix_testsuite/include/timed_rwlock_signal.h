/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "posixtest.h"

/* The lock becomes available during a signal handler, before the deadline.
 * The handler returns after the deadline. The interrupted acquisition must
 * then succeed and the worker must release its lock before destruction. */
static pthread_rwlock_t rwlock = PTHREAD_RWLOCK_INITIALIZER;
static struct timespec deadline;
static sigset_t signal_set;
static int ready[2];
static volatile sig_atomic_t handler_entered_fd;
static volatile sig_atomic_t handler_resume_fd;
static int lock_result;
static int unlock_result;

static void require(int success, const char *operation)
{
	if (!success) {
		fprintf(stderr, "%s failed\n", operation);
		exit(PTS_UNRESOLVED);
	}
}

static int reached_deadline(const struct timespec *now)
{
	return now->tv_sec > deadline.tv_sec ||
		(now->tv_sec == deadline.tv_sec && now->tv_nsec >= deadline.tv_nsec);
}

static void signal_handler(int sig PTS_ATTRIBUTE_UNUSED)
{
	int saved_errno = errno;
	char byte = 1;

	if (write(handler_entered_fd, &byte, 1) != 1 ||
	    read(handler_resume_fd, &byte, 1) != 1)
		_exit(PTS_UNRESOLVED);
	errno = saved_errno;
}

static void wait_for_byte(int fd, const char *operation)
{
	struct pollfd pfd = {fd, POLLIN, 0};
	char byte;

	require(poll(&pfd, 1, 3000) == 1 && (pfd.revents & POLLIN) &&
		read(fd, &byte, 1) == 1, operation);
}

static void *take_lock(void *arg PTS_ATTRIBUTE_UNUSED)
{
	const char byte = 1;

	require(pthread_sigmask(SIG_UNBLOCK, &signal_set, NULL) == 0,
		"unblock SIGUSR1 on worker");
	require(write(ready[1], &byte, 1) == 1, "write readiness");
	lock_result = TIMED_RWLOCK(&rwlock, &deadline);
	if (lock_result == 0)
		unlock_result = pthread_rwlock_unlock(&rwlock);
	return NULL;
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	struct sigaction action = {0};
	struct timespec now;
	struct timespec settle = {0, 20000000};
	const char byte = 1;
	int entered[2], resume[2];
	pthread_t worker;

	/* Also bound a deadlock in an otherwise unbounded pthread operation. */
	require(signal(SIGALRM, SIG_DFL) != SIG_ERR, "set watchdog disposition");
	require(sigemptyset(&signal_set) == 0 &&
		sigaddset(&signal_set, SIGALRM) == 0 &&
		pthread_sigmask(SIG_UNBLOCK, &signal_set, NULL) == 0,
		"unblock watchdog signal");
	alarm(12);
	require(sigemptyset(&signal_set) == 0 &&
		sigaddset(&signal_set, SIGUSR1) == 0 &&
		pthread_sigmask(SIG_BLOCK, &signal_set, NULL) == 0,
		"block SIGUSR1 on main thread");
	require(pipe(ready) == 0 && pipe(entered) == 0 && pipe(resume) == 0,
		"create handshake pipes");
	handler_entered_fd = entered[1];
	handler_resume_fd = resume[0];
	require(sigfillset(&action.sa_mask) == 0, "initialize handler mask");
	action.sa_handler = signal_handler;
	require(sigaction(SIGUSR1, &action, NULL) == 0, "install SIGUSR1 handler");
	require(pthread_rwlock_wrlock(&rwlock) == 0, "take conflicting lock");
	require(clock_gettime(CLOCK_REALTIME, &deadline) == 0, "read realtime clock");
	deadline.tv_sec += 2;
	require(pthread_create(&worker, NULL, take_lock, NULL) == 0, "create worker");
	wait_for_byte(ready[0], "worker readiness");
	/* Give the worker a chance to enter the timed acquisition. POSIX
	 * supplies no way to observe the exact point where it blocks. */
	require(nanosleep(&settle, NULL) == 0, "allow worker to reach its wait");
	require(pthread_kill(worker, SIGUSR1) == 0, "send SIGUSR1");
	wait_for_byte(entered[0], "handler entry");
	require(pthread_rwlock_unlock(&rwlock) == 0, "release conflicting lock");
	require(clock_gettime(CLOCK_REALTIME, &now) == 0, "read unlock time");
	require(!reached_deadline(&now), "release lock before deadline");
	require(clock_nanosleep(CLOCK_REALTIME, TIMER_ABSTIME, &deadline, NULL) == 0,
		"wait for deadline");
	require(write(resume[1], &byte, 1) == 1, "resume handler");
	require(pthread_join(worker, NULL) == 0, "join worker");
	if (lock_result != 0 || unlock_result != 0) {
		fprintf(stderr, "Timed lock returned %d and unlock returned %d\n",
			lock_result, unlock_result);
		return PTS_FAIL;
	}
	require(pthread_rwlock_destroy(&rwlock) == 0, "destroy unlocked rwlock");
	alarm(0);
	puts("Test PASSED");
	return PTS_PASS;
}
