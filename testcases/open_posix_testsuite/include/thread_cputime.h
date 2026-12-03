/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef LTP_POSIX_THREAD_CPUTIME_H
#define LTP_POSIX_THREAD_CPUTIME_H

#include "runtime_option.h"

static inline int pts_check_thread_cputime(void)
{
#ifdef _POSIX_THREAD_CPUTIME
	const long advertised = _POSIX_THREAD_CPUTIME;
#else
	const long advertised = 0;
#endif
	int status = pts_check_runtime_option(_SC_THREAD_CPUTIME, advertised,
					       "sysconf(_SC_THREAD_CPUTIME)");

	if (status == PTS_UNSUPPORTED)
		puts("sysconf(_SC_THREAD_CPUTIME): thread CPU time unsupported");
	return status;
}

#endif
