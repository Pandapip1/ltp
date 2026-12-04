/*
 * Copyright (c) 2004, Bull SA. All rights reserved.
 * Created by:  Laurent.Vivier@bull.net
 * This file is licensed under the GPL license.  For the full content
 * of this license, see the COPYING file at the top level of this
 * source tree.
 */

/*
 * assertion:
 *
 * The aio_read() function shall return the value -1 and set errno to
 * indicate error if the operation is not successfully queued.
 *
 * method:
 *
 *	- if Prioritized Input and Output option is supported, fill in an
 *	  aiocb with invalid aio_reqprio.
 *	- call aio_read
 *	- check aio_read return value
 */

#include "aio_priority_rejection.h"

int test_main(int argc PTS_ATTRIBUTE_UNUSED, char **argv PTS_ATTRIBUTE_UNUSED)
{
	return check_priority_rejection(aio_read, "aio_read/8-1.c", 0);
}
