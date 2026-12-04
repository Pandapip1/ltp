/*
    Copyright (c) 2003, Intel Corporation. All rights reserved.
    Created by:  majid.awad REMOVE-THIS AT intel DOT com
    This file is licensed under the GPL license.  For the full content
    of this license, see the COPYING file at the top level of this
    source tree.
 */

/* Removing a known absent semaphore name must fail with ENOENT. */

#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include "posixtest.h"

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	char name[16];
	sem_t *sem;
	int length, result, error;

	length = snprintf(name, sizeof(name), "/su41%08lx",
			  (unsigned long)getpid() & 0xffffffffUL);
	if (length < 0 || (size_t)length >= sizeof(name)) {
		puts("Could not format the semaphore name");
		return PTS_UNRESOLVED;
	}
	sem = sem_open(name, O_CREAT | O_EXCL, (mode_t)0600, 1U);
	if (sem == SEM_FAILED) {
		perror("sem_open");
		return PTS_UNRESOLVED;
	}
	if (sem_unlink(name) != 0) {
		perror("initial sem_unlink");
		sem_close(sem);
		return PTS_UNRESOLVED;
	}

	/* Keep the old object open. Its name is still absent. */
	errno = 0;
	result = sem_unlink(name);
	error = errno;
	if (sem_close(sem) != 0) {
		perror("sem_close");
		return PTS_UNRESOLVED;
	}
	if (result != -1 || error != ENOENT) {
		printf("sem_unlink returned %d with errno %d, expected -1/ENOENT\n",
		       result, error);
		return PTS_FAIL;
	}
	puts("TEST PASSED");
	return PTS_PASS;
}
