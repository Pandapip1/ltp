/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef LTP_POSIX_SPORADIC_SERVER_H
#define LTP_POSIX_SPORADIC_SERVER_H

#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include "posixtest.h"

#ifdef _POSIX_SPORADIC_SERVER
#define PTS_SPORADIC_SERVER_OPTION _POSIX_SPORADIC_SERVER
#else
#define PTS_SPORADIC_SERVER_OPTION (-1)
#endif

#ifdef _POSIX_THREAD_SPORADIC_SERVER
#define PTS_THREAD_SPORADIC_SERVER_OPTION _POSIX_THREAD_SPORADIC_SERVER
#else
#define PTS_THREAD_SPORADIC_SERVER_OPTION (-1)
#endif

#define PTS_SPORADIC_SERVER_DECLARED (PTS_SPORADIC_SERVER_OPTION >= 0)
#define PTS_SPORADIC_PRIORITY_DECLARED \
	(PTS_SPORADIC_SERVER_DECLARED || PTS_THREAD_SPORADIC_SERVER_OPTION >= 0)

static inline int pts_check_sporadic_option(int selector, long advertised,
					    const char *description)
{
	long supported;

	errno = 0;
	supported = sysconf(selector);
	if (supported == -1) {
		if (errno) {
			perror(description);
			return PTS_UNRESOLVED;
		}
		if (advertised > 0) {
			printf("%s contradicts the advertised option\n", description);
			return PTS_FAIL;
		}
		return PTS_UNSUPPORTED;
	}
	if (supported > 0 && advertised >= 0)
		return PTS_PASS;

	printf("Unexpected %s result: %ld (compile-time option: %ld)\n",
	       description, supported, advertised);
	return PTS_UNRESOLVED;
}

static inline int pts_check_sporadic_server(void)
{
	int status = pts_check_sporadic_option(_SC_SPORADIC_SERVER,
				PTS_SPORADIC_SERVER_OPTION, "sysconf(_SC_SPORADIC_SERVER)");

	if (status == PTS_UNSUPPORTED)
		puts("sysconf(_SC_SPORADIC_SERVER): sporadic server unsupported");
	return status;
}

static inline int pts_check_sporadic_priority(void)
{
	int status = pts_check_sporadic_option(_SC_SPORADIC_SERVER,
				PTS_SPORADIC_SERVER_OPTION, "sysconf(_SC_SPORADIC_SERVER)");

	if (status == PTS_UNSUPPORTED)
		status = pts_check_sporadic_option(_SC_THREAD_SPORADIC_SERVER,
				PTS_THREAD_SPORADIC_SERVER_OPTION,
				"sysconf(_SC_THREAD_SPORADIC_SERVER)");
	if (status == PTS_UNSUPPORTED)
		puts("Neither process nor thread sporadic server supported");
	return status;
}

#endif
