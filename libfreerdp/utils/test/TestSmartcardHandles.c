/**
 * The handles sent to the server name a native handle of this process only.
 *
 * A Windows application can keep its handles across a reconnection and send them to the next
 * client. When the client numbers its handles from 1 in each process, as macOS does, such a
 * handle must not name the context or card that now has the same native number.
 */
#include <stdio.h>

#include <winpr/crt.h>
#include <winpr/smartcard.h>

#include <freerdp/channels/scard.h>
#include <freerdp/utils/smartcard_pack.h>

static BOOL raw_context(REDIR_SCARDCONTEXT* redir, ULONG_PTR value)
{
	ZeroMemory(redir, sizeof(*redir));
	redir->cbContext = sizeof(ULONG_PTR);
	CopyMemory(redir->pbContext, &value, sizeof(value));
	return TRUE;
}

static BOOL raw_handle(REDIR_SCARDHANDLE* redir, ULONG_PTR value)
{
	ZeroMemory(redir, sizeof(*redir));
	redir->cbHandle = sizeof(ULONG_PTR);
	CopyMemory(redir->pbHandle, &value, sizeof(value));
	return TRUE;
}

int TestSmartcardHandles(int argc, char* argv[])
{
	WINPR_UNUSED(argc);
	WINPR_UNUSED(argv);

	/* The NULL context of SCardListReaders, and the absent card, stay 0 both ways. */
	REDIR_SCARDCONTEXT ctx = WINPR_C_ARRAY_INIT;
	REDIR_SCARDHANDLE card = WINPR_C_ARRAY_INIT;
	smartcard_scard_context_native_to_redir(&ctx, 0);
	smartcard_scard_handle_native_to_redir(&card, 0);
	ULONG_PTR sent = 0;
	CopyMemory(&sent, ctx.pbContext, sizeof(sent));
	if ((sent != 0) || (smartcard_scard_context_native_from_redir(&ctx) != 0))
	{
		(void)fprintf(stderr, "context 0 sent as 0x%" PRIXPTR "\n", (uintptr_t)sent);
		return -1;
	}
	CopyMemory(&sent, card.pbHandle, sizeof(sent));
	if ((sent != 0) || (smartcard_scard_handle_native_from_redir(&card) != 0))
	{
		(void)fprintf(stderr, "card 0 sent as 0x%" PRIXPTR "\n", (uintptr_t)sent);
		return -1;
	}

	for (ULONG_PTR native = 1; native < 4096; native++)
	{
		/* Round trip. */
		smartcard_scard_context_native_to_redir(&ctx, (SCARDCONTEXT)native);
		smartcard_scard_handle_native_to_redir(&card, (SCARDHANDLE)native);
		if ((smartcard_scard_context_native_from_redir(&ctx) != (SCARDCONTEXT)native) ||
		    (smartcard_scard_handle_native_from_redir(&card) != (SCARDHANDLE)native))
		{
			(void)fprintf(stderr, "handle 0x%" PRIXPTR " does not come back\n",
			              (uintptr_t)native);
			return -1;
		}

		/* The server never sees the native number, which another process also hands out. */
		CopyMemory(&sent, ctx.pbContext, sizeof(sent));
		if ((sent == native) || (sent == 0) || (sent > UINT32_MAX))
		{
			(void)fprintf(stderr, "context 0x%" PRIXPTR " sent as 0x%" PRIXPTR "\n",
			              (uintptr_t)native, (uintptr_t)sent);
			return -1;
		}

		/* A handle the server kept from an earlier process, which sent its native numbers
		 * unchanged or masked with another key, does not name a handle of this process. */
		raw_context(&ctx, native);
		raw_handle(&card, native);
		const SCARDCONTEXT foreignContext = smartcard_scard_context_native_from_redir(&ctx);
		const SCARDHANDLE foreignCard = smartcard_scard_handle_native_from_redir(&card);
		if ((foreignContext < 4096) || (foreignCard < 4096))
		{
			(void)fprintf(stderr, "stale handle 0x%" PRIXPTR " names native 0x%" PRIXPTR "\n",
			              (uintptr_t)native, (uintptr_t)foreignContext);
			return -1;
		}
	}

	return 0;
}
