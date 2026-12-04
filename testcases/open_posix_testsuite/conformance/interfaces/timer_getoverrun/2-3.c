/*
 * Copyright (c) 2002, Intel Corporation. All rights reserved.
 * Copyright (c) 2002, Jim Houston. All rights reserved.
 * Created by:  julie.n.fleischer REMOVE-THIS AT intel DOT com
 * Patched by:  jim.houston REMOVE-THIS AT attbi DOT com
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.
 *
 * Verify overrun accounting for a periodic timer at twice clock
 * resolution. Measure intervals around the arm and signal-acceptance
 * operations so scheduling delay contributes to the expected count.
 */

#include <limits.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include "posixtest.h"

#define NSEC_PER_SEC 1000000000LL

static long long elapsed_ns(const struct timespec *start,
			    const struct timespec *end)
{
	const long long max_elapsed = LLONG_MAX - NSEC_PER_SEC;
	unsigned long long seconds;
	long nanos;

	if (end->tv_sec < start->tv_sec ||
	    (end->tv_sec == start->tv_sec && end->tv_nsec <= start->tv_nsec))
		return 0;

	seconds = (unsigned long long)end->tv_sec -
		  (unsigned long long)start->tv_sec;
	nanos = end->tv_nsec - start->tv_nsec;
	if (nanos < 0) {
		seconds--;
		nanos += NSEC_PER_SEC;
	}

	/* Leave room for the observer's quantization in the upper bound.
	 * An overrun count over this duration already exceeds INT_MAX
	 * even at the largest interval admitted by this test. */
	if (seconds > (unsigned long long)(max_elapsed - nanos) / NSEC_PER_SEC)
		return max_elapsed;

	return (long long)seconds * NSEC_PER_SEC + nanos;
}

static long long expected_count(long long elapsed, long long interval,
				long limit)
{
	long long count;
	if (elapsed <= NSEC_PER_SEC)
		return 0;
	count = (elapsed - NSEC_PER_SEC) / interval;
	return count < limit ? count : limit;
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
#ifndef _POSIX_REALTIME_SIGNALS
	printf("_POSIX_REALTIME_SIGNALS is not defined\n");
	return PTS_UNTESTED;
#endif
	struct timespec arm_before, arm_after, accept_before, accept_after;
	struct timespec timer_res, observer_res, delay = {2, 0};
	struct sigevent event = {0};
	struct itimerspec timer = {0};
	sigset_t set;
	siginfo_t info;
	timer_t id;
	long long interval, quantum, min, max;
	long limit;
	int overruns;

	if (sigemptyset(&set) == -1 || sigaddset(&set, SIGCONT) == -1 ||
	    sigprocmask(SIG_BLOCK, &set, NULL) == -1) {
		perror("could not block the timer signal");
		return PTS_UNRESOLVED;
	}
	if (clock_getres(CLOCK_REALTIME, &timer_res) == -1 ||
	    clock_getres(CLOCK_MONOTONIC, &observer_res) == -1) {
		perror("clock_getres");
		return PTS_UNRESOLVED;
	}
	if (timer_res.tv_sec || timer_res.tv_nsec <= 0 ||
	    timer_res.tv_nsec >= NSEC_PER_SEC || observer_res.tv_sec ||
	    observer_res.tv_nsec <= 0 || observer_res.tv_nsec >= NSEC_PER_SEC) {
		printf("clock resolution must be below one second\n");
		return PTS_UNRESOLVED;
	}
	limit = sysconf(_SC_DELAYTIMER_MAX);
	if (limit < _POSIX_DELAYTIMER_MAX || limit > INT_MAX) {
		printf("invalid timer overrun limit: %ld\n", limit);
		return PTS_UNRESOLVED;
	}
	interval = 2LL * timer_res.tv_nsec;
	quantum = observer_res.tv_nsec;
	timer.it_interval.tv_sec = interval / NSEC_PER_SEC;
	timer.it_interval.tv_nsec = interval % NSEC_PER_SEC;
	timer.it_value.tv_sec = 1;
	event.sigev_notify = SIGEV_SIGNAL;
	event.sigev_signo = SIGCONT;
	if (timer_create(CLOCK_REALTIME, &event, &id) == -1) {
		perror("timer_create");
		return PTS_UNRESOLVED;
	}

	if (clock_gettime(CLOCK_MONOTONIC, &arm_before) == -1 ||
	    timer_settime(id, 0, &timer, NULL) == -1 ||
	    clock_gettime(CLOCK_MONOTONIC, &arm_after) == -1 ||
	    nanosleep(&delay, NULL) == -1 ||
	    clock_gettime(CLOCK_MONOTONIC, &accept_before) == -1) {
		perror("could not arm or observe the periodic timer");
		return PTS_UNRESOLVED;
	}
	if (sigwaitinfo(&set, &info) != SIGCONT || info.si_code != SI_TIMER) {
		printf("could not accept the timer signal\n");
		return PTS_UNRESOLVED;
	}
	if (clock_gettime(CLOCK_MONOTONIC, &accept_after) == -1) {
		perror("clock_gettime");
		return PTS_UNRESOLVED;
	}
	overruns = timer_getoverrun(id);
	if (overruns == -1 || timer_delete(id) == -1) {
		perror("could not read or delete the timer");
		return PTS_UNRESOLVED;
	}

	/* The earliest acceptance against the latest arm produces the
	 * lower bound. Use the opposite endpoints for the upper bound.
	 * Widen only for clock quantization and rounding of the first
	 * relative deadline. */
	min = expected_count(elapsed_ns(&arm_after, &accept_before) -
			     quantum - timer_res.tv_nsec - 1, interval, limit);
	max = expected_count(elapsed_ns(&arm_before, &accept_after) +
			     quantum, interval, limit);
	if (min == 0) {
		printf("timer did not remain pending long enough to measure an overrun\n");
		return PTS_UNRESOLVED;
	}
	if (overruns < min || overruns > max) {
		printf("FAIL: %d overruns, expected [%lld, %lld] at %lld ns "
		       "interval, reported limit %ld\n",
		       overruns, min, max, interval, limit);
		return PTS_FAIL;
	}
	printf("Test PASSED: %d overruns in [%lld, %lld]\n", overruns, min, max);
	return PTS_PASS;
}
