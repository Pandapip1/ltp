/*
* Copyright (c) 2005, Bull S.A..  All rights reserved.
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

* This sample test aims to check the following assertion:
*
* The function does not return EINTR

* The steps are:
* -> kill a thread which calls pthread_setschedparam
* -> check that EINTR is never returned

*/

/******************************************************************************/
/*********************** standard includes ************************************/
/******************************************************************************/
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sched.h>
#include <semaphore.h>
#include <errno.h>
#include <signal.h>

/******************************************************************************/
/***********************   Test framework   ***********************************/
/******************************************************************************/
#include "../testfrmw/testfrmw.h"
#include "../testfrmw/testfrmw.c"
/* This header is responsible for defining the following macros:
 * UNRESOLVED(ret, descr);
 *    where descr is a description of the error and ret is an int
 *   (error code for example)
 * FAILED(descr);
 *    where descr is a short text saying why the test has failed.
 * PASSED();
 *    No parameter.
 *
 * Both three macros shall terminate the calling process.
 * The testcase shall not terminate in any other maneer.
 *
 * The other file defines the functions
 * void output_init()
 * void output(char * string, ...)
 *
 * Those may be used to output information.
 */

/******************************************************************************/
/***************************** Configuration **********************************/
/******************************************************************************/
#ifndef VERBOSE
#define VERBOSE 1
#endif

#define WITH_SYNCHRO

/******************************************************************************/
/*****************************    Test case   *********************************/
/******************************************************************************/

#ifdef __clang__
#define LOCK_ATTRIBUTE(...) __attribute__((__VA_ARGS__))
#else
#define LOCK_ATTRIBUTE(...)
#endif

struct LOCK_ATTRIBUTE(capability("mutex")) stop_mutex {
	pthread_mutex_t mutex;
};

static struct stop_mutex run_lock = { PTHREAD_MUTEX_INITIALIZER };
static int running LOCK_ATTRIBUTE(guarded_by(run_lock)) = 1;

static void lock_running(void) LOCK_ATTRIBUTE(acquire_capability(run_lock))
	LOCK_ATTRIBUTE(no_thread_safety_analysis);
static void lock_running(void)
{
	int ret = pthread_mutex_lock(&run_lock.mutex);

	if (ret)
		UNRESOLVED(ret, "Unable to lock the stop state");
}

static void unlock_running(void) LOCK_ATTRIBUTE(release_capability(run_lock))
	LOCK_ATTRIBUTE(no_thread_safety_analysis);
static void unlock_running(void)
{
	int ret = pthread_mutex_unlock(&run_lock.mutex);

	if (ret)
		UNRESOLVED(ret, "Unable to unlock the stop state");
}

static int keep_running(void)
{
	int value;

	lock_running();
	value = running;
	unlock_running();
	return value;
}

static unsigned long count_ope = 0;
#ifdef WITH_SYNCHRO
static sem_t semsig1;
static sem_t semsig2;
static volatile sig_atomic_t received1, received2;
static int handled1, handled2;
#endif

static sigset_t usersigs;

typedef struct {
	int sig;
#ifdef WITH_SYNCHRO
	sem_t *sem;
	unsigned long sent;
#endif
} thestruct;

/* the following function keeps on sending the signal to the process */
static void *sendsig(void *arg)
{
	thestruct *thearg = (thestruct *) arg;
	int ret;
	pid_t process;

	process = getpid();

	/* We block the signals SIGUSR1 and SIGUSR2 for this THREAD */
	ret = pthread_sigmask(SIG_BLOCK, &usersigs, NULL);

	if (ret != 0) {
		UNRESOLVED(ret,
			   "Unable to block SIGUSR1 and SIGUSR2 in signal thread");
	}

	while (keep_running()) {
#ifdef WITH_SYNCHRO

		if ((ret = sem_wait(thearg->sem))) {
			UNRESOLVED(errno, "Sem_wait in sendsig");
		}

		if (!keep_running())
			break;

		thearg->sent++;
#endif

		ret = kill(process, thearg->sig);

		if (ret != 0) {
			UNRESOLVED(errno, "Kill in sendsig");
		}

	}

	return NULL;
}

/* Next are the signal handlers. */
/* This one is registered for signal SIGUSR1 */
static void sighdl1(int sig PTS_ATTRIBUTE_UNUSED)
{
#ifdef WITH_SYNCHRO

	received1 = 1;
#endif
}

/* This one is registered for signal SIGUSR2 */
static void sighdl2(int sig PTS_ATTRIBUTE_UNUSED)
{
#ifdef WITH_SYNCHRO

	received2 = 1;
#endif
}

/* Test function -- calls pthread_setschedparam() and checks that EINTR is never returned. */
static void *test(void *arg)
{
	int ret = 0;
	int pol1, pol2;

	struct sched_param sp1, sp2;

	pol1 = SCHED_FIFO;
	pol2 = SCHED_RR;
	sp1.sched_priority = sched_get_priority_min(SCHED_FIFO);
	sp2.sched_priority = sched_get_priority_min(SCHED_RR);

	/* We don't block the signals SIGUSR1 and SIGUSR2 for this THREAD */
	ret = pthread_sigmask(SIG_UNBLOCK, &usersigs, NULL);

	if (ret != 0) {
		UNRESOLVED(ret,
			   "Unable to unblock SIGUSR1 and SIGUSR2 in worker thread");
	}

	while (keep_running()) {
		count_ope++;
		ret = pthread_setschedparam(*(pthread_t *) arg, pol1, &sp1);

		if (ret == EINTR) {
			FAILED("EINTR was returned");
		}

		ret = pthread_setschedparam(*(pthread_t *) arg, pol2, &sp2);

		if (ret == EINTR) {
			FAILED("EINTR was returned");
		}

#ifdef WITH_SYNCHRO
		/* Each sender waits for this acknowledgment before sending
		 * again. The handlers only record delivery. */
		if (received1) {
			received1 = 0;
			handled1 = 1;
			if (sem_post(&semsig1))
				UNRESOLVED(errno, "Unable to acknowledge SIGUSR1");
		}
		if (received2) {
			received2 = 0;
			handled2 = 1;
			if (sem_post(&semsig2))
				UNRESOLVED(errno, "Unable to acknowledge SIGUSR2");
		}
#endif
	}

	return NULL;
}

/* Main function */
int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	int ret;
	pthread_t th_work, th_sig1, th_sig2, me;
	thestruct arg1, arg2;

	struct sigaction sa;

	/* Initialize output routine */
	output_init();

	/* We prepare a signal set which includes SIGUSR1 and SIGUSR2 */
	sigemptyset(&usersigs);

	ret = sigaddset(&usersigs, SIGUSR1);

	ret |= sigaddset(&usersigs, SIGUSR2);

	if (ret != 0) {
		UNRESOLVED(ret, "Unable to add SIGUSR1 or 2 to a signal set");
	}

	/* We now block the signals SIGUSR1 and SIGUSR2 for this THREAD */
	ret = pthread_sigmask(SIG_BLOCK, &usersigs, NULL);

	if (ret != 0) {
		UNRESOLVED(ret,
			   "Unable to block SIGUSR1 and SIGUSR2 in main thread");
	}
#ifdef WITH_SYNCHRO
	if (sem_init(&semsig1, 0, 1)) {
		UNRESOLVED(errno, "Semsig1  init");
	}

	if (sem_init(&semsig2, 0, 1)) {
		UNRESOLVED(errno, "Semsig2  init");
	}
#endif

	/* We need to register the signal handlers for the PROCESS */
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sa.sa_handler = sighdl1;

	if ((ret = sigaction(SIGUSR1, &sa, NULL))) {
		UNRESOLVED(ret, "Unable to register signal handler1");
	}

	sa.sa_handler = sighdl2;

	if ((ret = sigaction(SIGUSR2, &sa, NULL))) {
		UNRESOLVED(ret, "Unable to register signal handler2");
	}

	me = pthread_self();

	if ((ret = pthread_create(&th_work, NULL, test, &me))) {
		UNRESOLVED(ret, "Worker thread creation failed");
	}

	arg1.sig = SIGUSR1;
	arg2.sig = SIGUSR2;
#ifdef WITH_SYNCHRO
	arg1.sem = &semsig1;
	arg1.sent = 0;
	arg2.sem = &semsig2;
	arg2.sent = 0;
#endif

	if ((ret = pthread_create(&th_sig1, NULL, sendsig, (void *)&arg1))) {
		UNRESOLVED(ret, "Signal 1 sender thread creation failed");
	}

	if ((ret = pthread_create(&th_sig2, NULL, sendsig, (void *)&arg2))) {
		UNRESOLVED(ret, "Signal 2 sender thread creation failed");
	}

	/* Let's wait for a while now */
	sleep(1);

	/* Release either sender even if no handler posts its semaphore again. */
	lock_running();
	running = 0;
	unlock_running();
#ifdef WITH_SYNCHRO
	if (sem_post(&semsig1) || sem_post(&semsig2))
		UNRESOLVED(errno, "Unable to wake signal sender for shutdown");
#endif

	if ((ret = pthread_join(th_sig1, NULL))) {
		UNRESOLVED(ret, "Signal 1 sender thread join failed");
	}

	if ((ret = pthread_join(th_sig2, NULL))) {
		UNRESOLVED(ret, "Signal 2 sender thread join failed");
	}

	if ((ret = pthread_join(th_work, NULL))) {
		UNRESOLVED(ret, "Worker thread join failed");
	}
#ifdef WITH_SYNCHRO
	if (!handled1 || !handled2) {
		output("Signals handled: SIGUSR1=%d, SIGUSR2=%d\n",
		       (int)handled1, (int)handled2);
		FAILED("Worker did not handle both signals during the test");
	}
#endif
	if (!count_ope)
		FAILED("Worker did not call pthread_setschedparam during the test");
#if VERBOSE > 0
	output("Test executed successfully.\n");

	output("  %lu operations.\n", count_ope);

#ifdef WITH_SYNCHRO
	output("  %lu signals were sent meanwhile.\n", arg1.sent + arg2.sent);

#endif
#endif
	PASSED;
}
