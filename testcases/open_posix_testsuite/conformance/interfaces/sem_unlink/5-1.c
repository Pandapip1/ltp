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

*/

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <semaphore.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "posixtest.h"

#ifdef _XOPEN_NAME_MAX
#define TEST_NAME_LIMIT _XOPEN_NAME_MAX
#else
#define TEST_NAME_LIMIT _POSIX_NAME_MAX
#endif

#ifdef _XOPEN_PATH_MAX
#define TEST_PATH_LIMIT _XOPEN_PATH_MAX
#else
#define TEST_PATH_LIMIT _POSIX_PATH_MAX
#endif

/* A name longer than the POSIX limits may or may not be accepted.
 * If sem_open creates it, sem_unlink must accept that same name. */
static int check_name(size_t length)
{
	char name[TEST_PATH_LIMIT + TEST_NAME_LIMIT + 4];
	sem_t *sem;
	int prefix, result, error;

	prefix = snprintf(name, sizeof(name), "/su51%08lx",
			  (unsigned long)getpid() & 0xffffffffUL);
	if (prefix < 0 || (size_t)prefix > length || length >= sizeof(name))
		return PTS_UNRESOLVED;
	memset(name + prefix, 'x', length - (size_t)prefix);
	name[length] = '\0';

	sem = sem_open(name, O_CREAT | O_EXCL, (mode_t)0600, 1U);
	if (sem == SEM_FAILED) {
		if (errno != ENAMETOOLONG && errno != EINVAL) {
			perror("sem_open");
			return PTS_UNRESOLVED;
		}
		/* This name was rejected without creating an object. POSIX
		 * permits ENAMETOOLONG here but does not require it. */
		if (sem_unlink(name) != -1) {
			puts("sem_unlink succeeded for the rejected name");
			return PTS_FAIL;
		}
		return PTS_PASS;
	}

	result = sem_unlink(name);
	error = errno;
	if (sem_close(sem) != 0) {
		perror("sem_close");
		return PTS_UNRESOLVED;
	}
	if (result != 0) {
		printf("sem_unlink rejected a name accepted by sem_open: errno %d\n",
		       error);
		return PTS_FAIL;
	}
	return PTS_PASS;
}

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	int result;

	/* Count the leading slash separately from the component. */
	result = check_name((size_t)TEST_NAME_LIMIT + 2);
	if (result != PTS_PASS)
		return result;
	result = check_name((size_t)TEST_PATH_LIMIT + 1);
	if (result != PTS_PASS)
		return result;
	puts("TEST PASSED");
	return PTS_PASS;
}
