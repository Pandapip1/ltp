/*
 * Copyright (c) 2002, Intel Corporation. All rights reserved.
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.
 *
 * If there are no mappings in the specified address range, then munmap() has
 * no effect. To get a valid address range which is safe to call munmap() on
 * we first map some arbitrary memory allowing the OS to select the address
 * then unmap it. We then call munmap() on the same address again to perform
 * the test.
 *
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "posixtest.h"

#define TNAME "munmap/2-1.c"

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	int rc;
	long map_size = sysconf(_SC_PAGESIZE);
	void *map_addr;

	if (map_size <= 0) {
		puts("Failed to determine the page size");
		return PTS_UNRESOLVED;
	}

	map_addr = mmap(NULL, (size_t)map_size, PROT_NONE,
			MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (map_addr == MAP_FAILED) {
		printf("Failed to map memory: %s (%d)\n",
		       strerror(errno),
		       errno);
		return PTS_UNRESOLVED;
	}

	rc = munmap(map_addr, (size_t)map_size);
	if (rc != 0) {
		printf("Failed to unmap memory: %s (%d)\n",
		       strerror(errno),
		       errno);
		return PTS_UNRESOLVED;
	}

	rc = munmap(map_addr, (size_t)map_size);
	if (rc != 0) {
		printf("Test FAILED " TNAME " Error at munmap(): %s (%d)\n",
		       strerror(errno),
		       errno);
		return PTS_FAIL;
	}

	printf("Test PASSED\n");
	return PTS_PASS;
}
