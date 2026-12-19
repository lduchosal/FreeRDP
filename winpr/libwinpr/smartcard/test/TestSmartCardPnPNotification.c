
#include <winpr/crt.h>
#include <winpr/synch.h>
#include <winpr/thread.h>
#include <winpr/sysinfo.h>
#include <winpr/smartcard.h>

/* SCardGetStatusChange with the "\\?PnP?\Notification" reader: it reports the number of readers
 * in the high word of dwEventState, waits while that number does not change and can be cancelled.
 * Skipped when no smart card service is available. */

static const char pnp_reader[] = "\\\\?PnP?\\Notification";

static DWORD count_readers(SCARDCONTEXT hSC)
{
	LPSTR mszReaders = nullptr;
	DWORD cchReaders = SCARD_AUTOALLOCATE;
	DWORD count = 0;

	if (SCardListReadersA(hSC, nullptr, (LPSTR)&mszReaders, &cchReaders) != SCARD_S_SUCCESS)
		return 0;

	for (LPCSTR cur = mszReaders; cur && *cur; cur += strlen(cur) + 1)
		count++;

	(void)SCardFreeMemory(hSC, mszReaders);
	return count;
}

static DWORD WINAPI cancel_thread(LPVOID arg)
{
	SCARDCONTEXT* hSC = arg;
	Sleep(500);
	(void)SCardCancel(*hSC);
	return 0;
}

int TestSmartCardPnPNotification(int argc, char* argv[])
{
	int rc = -1;
	SCARDCONTEXT hSC = 0;
	HANDLE thread = nullptr;

	WINPR_UNUSED(argc);
	WINPR_UNUSED(argv);

	LONG status = SCardEstablishContext(SCARD_SCOPE_USER, nullptr, nullptr, &hSC);
	if (status != SCARD_S_SUCCESS)
	{
		printf("SCardEstablishContext failure: %s (0x%08" PRIX32 "), skipping\n",
		       SCardGetErrorString(status), status);
		return 0;
	}

	const DWORD readers = count_readers(hSC);
	SCARD_READERSTATEA state = { .szReader = pnp_reader };

	/* a caller that knows no reader is told about the present ones at once */
	if (readers > 0)
	{
		status = SCardGetStatusChangeA(hSC, 0, &state, 1);
		if ((status != SCARD_S_SUCCESS) || ((state.dwEventState & SCARD_STATE_CHANGED) == 0))
		{
			printf("unaware: status 0x%08" PRIX32 " event 0x%08" PRIX32 ", expected a change\n",
			       status, state.dwEventState);
			goto fail;
		}
#if defined(__APPLE__)
		if ((state.dwEventState >> 16) != readers)
		{
			printf("unaware: %" PRIu32 " readers reported, %" PRIu32 " present\n",
			       state.dwEventState >> 16, readers);
			goto fail;
		}
#endif
	}

	/* the number of readers is known: the call waits for the timeout */
	state.dwCurrentState = state.dwEventState & ~(DWORD)SCARD_STATE_CHANGED;
	if (readers == 0)
		state.dwCurrentState = 0;

	const UINT64 start = GetTickCount64();
	status = SCardGetStatusChangeA(hSC, 1000, &state, 1);
	const UINT64 waited = GetTickCount64() - start;
	if ((status != SCARD_E_TIMEOUT) || (waited < 800))
	{
		printf("known: status 0x%08" PRIX32 " after %" PRIu64 " ms, expected a timeout after 1000 "
		       "ms\n",
		       status, waited);
		goto fail;
	}

	/* an infinite wait ends with SCardCancel */
	thread = CreateThread(nullptr, 0, cancel_thread, &hSC, 0, nullptr);
	if (!thread)
		goto fail;

	status = SCardGetStatusChangeA(hSC, INFINITE, &state, 1);
	if (status != SCARD_E_CANCELLED)
	{
		printf("cancel: status 0x%08" PRIX32 ", expected SCARD_E_CANCELLED\n", status);
		goto fail;
	}

	rc = 0;
fail:
	if (thread)
	{
		(void)WaitForSingleObject(thread, INFINITE);
		(void)CloseHandle(thread);
	}
	(void)SCardReleaseContext(hSC);
	return rc;
}
