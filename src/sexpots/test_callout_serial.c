/* Test-only pseudo-terminal modem. The first client byte selects a
 * simulated call with normal output, stalled CTS or carrier loss at flush.
 * The service thread changes signals and the status thread reads them. */
#include <errno.h>
#include <stdatomic.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "comio.h"

static atomic_int mode;

int __wrap_comGetModemStatus(COM_HANDLE handle)
{
	(void)handle;
	int current = mode;
	return (current ? COM_DCD : 0) | (current == 'S' ? 0 : COM_CTS);
}

bool __wrap_comRaiseDTR(COM_HANDLE handle)
{
	(void)handle;
	return true;
}

bool __wrap_comLowerDTR(COM_HANDLE handle)
{
	(void)handle;
	mode = 0;
	return true;
}

int __wrap_comWriteBuf(COM_HANDLE handle, const BYTE* buf, size_t len)
{
	if (!mode && len) {
		mode = buf[0];
		return 1;
	}
	if (mode == 'S') {
		errno = EAGAIN;
		return COM_ERROR;
	}
	return write(handle, buf, len);
}

bool __wrap_comDrainOutput(COM_HANDLE handle)
{
	if (tcdrain(handle) != 0)
		return false;
	if (mode == 'D')
		mode = 0;
	return true;
}
