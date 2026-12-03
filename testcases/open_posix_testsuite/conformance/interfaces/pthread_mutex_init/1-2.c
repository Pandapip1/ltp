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

 * Compare a mutex initialized with NULL attributes with one initialized
 * with a default attribute object. A worker on another thread must see
 * each mutex as busy while its owner holds it, and must acquire and
 * release it after the owner unlocks it.
 */

 /*
  * - adam.li@intel.com 2004-05-09
  *   Add to PTS. Please refer to http://nptl.bullopensource.org/phpBB/
  *   for general information
  */

/********************************************************************************************/
/****************************** standard includes *****************************************/
/********************************************************************************************/
#include <pthread.h>
#include <semaphore.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <stdarg.h>
#include <stdlib.h>

/********************************************************************************************/
/******************************   Test framework   *****************************************/
/********************************************************************************************/
#include "../testfrmw/testfrmw.h"
#include "../testfrmw/testfrmw.c"
 /* This header is responsible for defining the following macros:
  * UNRESOLVED(ret, descr);
  *    where descr is a description of the error and ret is an int (error code for example)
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

struct lock_case {
	pthread_mutex_t *mutex;
	sem_t checked;
	sem_t released;
	int busy;
	int acquired;
	int unlocked;
};

static void *check_contention(void *arg)
{
	struct lock_case *test = arg;

	test->busy = pthread_mutex_trylock(test->mutex);
	if (test->busy == 0)
		pthread_mutex_unlock(test->mutex);
	if (sem_post(&test->checked))
		UNRESOLVED(errno, "Notify mutex owner");
	while (sem_wait(&test->released)) {
		if (errno != EINTR)
			UNRESOLVED(errno, "Wait for mutex owner");
	}
	test->acquired = pthread_mutex_trylock(test->mutex);
	if (test->acquired == 0)
		test->unlocked = pthread_mutex_unlock(test->mutex);
	return NULL;
}

static void check_mutex(pthread_mutexattr_t *attr)
{
	pthread_mutex_t mutex;
	struct lock_case test = {0};
	pthread_t worker;
	int error;

	test.mutex = &mutex;
	error = pthread_mutex_init(&mutex, attr);
	if (error)
		UNRESOLVED(error, "Initialize mutex");
	if (sem_init(&test.checked, 0, 0) || sem_init(&test.released, 0, 0))
		UNRESOLVED(errno, "Initialize synchronization semaphores");
	error = pthread_mutex_lock(&mutex);
	if (error)
		FAILED("Initial mutex lock failed");
	error = pthread_create(&worker, NULL, check_contention, &test);
	if (error)
		UNRESOLVED(error, "Create contention worker");
	while (sem_wait(&test.checked)) {
		if (errno != EINTR)
			UNRESOLVED(errno, "Wait for worker's contention check");
	}
	if (test.busy != EBUSY)
		FAILED("A mutex held by another thread did not report EBUSY");
	if (pthread_mutex_unlock(&mutex))
		FAILED("Owner could not unlock the mutex");
	if (sem_post(&test.released))
		UNRESOLVED(errno, "Notify worker of mutex release");
	error = pthread_join(worker, NULL);
	if (error)
		UNRESOLVED(error, "Join contention worker");
	if (test.acquired || test.unlocked)
		FAILED("Worker could not acquire and release the unlocked mutex");
	if (pthread_mutex_destroy(&mutex))
		FAILED("Could not destroy the unlocked mutex");
	if (sem_destroy(&test.checked) || sem_destroy(&test.released))
		UNRESOLVED(errno, "Destroy synchronization semaphores");
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	pthread_mutexattr_t attr;
	int error;

	output_init();
	error = pthread_mutexattr_init(&attr);
	if (error)
		UNRESOLVED(error, "Initialize default mutex attributes");
	check_mutex(NULL);
	check_mutex(&attr);
	error = pthread_mutexattr_destroy(&attr);
	if (error)
		UNRESOLVED(error, "Destroy default mutex attributes");
	PASSED;
}
