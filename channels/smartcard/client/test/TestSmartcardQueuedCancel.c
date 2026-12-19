/**
 * FreeRDP: A Remote Desktop Protocol Implementation
 * Regression test: SCardCancel must end the SCardGetStatusChange calls the server sent before it,
 * also those still queued in the client, and none sent after it.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <stdio.h>

#include <winpr/crt.h>
#include <winpr/stream.h>
#include <winpr/synch.h>

#include <freerdp/freerdp.h>
#include <freerdp/addin.h>
#include <freerdp/client/channels.h>
#include <freerdp/channels/rdpdr.h>
#include <freerdp/channels/scard.h>
#include <freerdp/utils/smartcard_operations.h>
#include <freerdp/utils/smartcard_pack.h>

enum
{
	IRP_ESTABLISH,
	IRP_RUNNING,
	IRP_QUEUED,
	IRP_CANCEL,
	IRP_AFTER,
	IRP_RELEASE,
	IRP_COUNT
};

static DEVICE* device = nullptr;
static IRP* completed[IRP_COUNT] = WINPR_C_ARRAY_INIT;
static HANDLE done[IRP_COUNT] = WINPR_C_ARRAY_INIT;

static UINT register_device(DEVMAN* devman, DEVICE* dev)
{
	WINPR_UNUSED(devman);
	device = dev;
	return CHANNEL_RC_OK;
}

static UINT irp_complete(IRP* irp)
{
	completed[irp->CompletionId] = irp;
	(void)SetEvent(done[irp->CompletionId]);
	return CHANNEL_RC_OK;
}

static UINT irp_discard(IRP* irp)
{
	Stream_Free(irp->input, TRUE);
	Stream_Free(irp->output, TRUE);
	free(irp);
	return CHANNEL_RC_OK;
}

static BOOL send_irp(UINT32 id, SMARTCARD_OPERATION* op)
{
	BOOL rc = FALSE;
	wStream* payload = Stream_New(nullptr, 1024);
	IRP* irp = calloc(1, sizeof(IRP));
	done[id] = CreateEvent(nullptr, TRUE, FALSE, nullptr);
	if (!payload || !irp || !done[id])
		goto fail;
	if (smartcard_irp_device_control_encode_request(payload, op) != SCARD_S_SUCCESS)
		goto fail;

	const size_t length = Stream_GetPosition(payload);
	irp->input = Stream_New(nullptr, RDPDR_DEVICE_IO_CONTROL_REQ_HDR_LENGTH + length);
	irp->output = Stream_New(nullptr, 2048);
	if (!irp->input || !irp->output)
		goto fail;

	Stream_Write_UINT32(irp->input, 2048);
	Stream_Write_UINT32(irp->input, (UINT32)length);
	Stream_Write_UINT32(irp->input, op->ioControlCode);
	Stream_Zero(irp->input, 20);
	Stream_Write(irp->input, Stream_Buffer(payload), length);
	Stream_SealLength(irp->input);
	Stream_SetPosition(irp->input, 0);
	Stream_Zero(irp->output, RDPDR_DEVICE_IO_RESPONSE_LENGTH);

	irp->device = device;
	irp->CompletionId = id;
	irp->MajorFunction = IRP_MJ_DEVICE_CONTROL;
	irp->Complete = irp_complete;
	irp->Discard = irp_discard;
	rc = device->IRPRequest(device, irp) == CHANNEL_RC_OK;
	irp = nullptr;

fail:
	if (irp)
		(void)irp_discard(irp);
	Stream_Free(payload, TRUE);
	return rc;
}

static LONG irp_result(UINT32 id, SMARTCARD_OPERATION* op)
{
	wStream* s = completed[id]->output;
	Stream_SetPosition(s, RDPDR_DEVICE_IO_RESPONSE_LENGTH);
	if (smartcard_irp_device_control_decode_response(s, op->ioControlCode, op) != SCARD_S_SUCCESS)
		return SCARD_F_INTERNAL_ERROR;
	return op->returnCode;
}

static WCHAR reader[] = { 'x', 0 };
static SCARD_READERSTATEW states[IRP_COUNT] = WINPR_C_ARRAY_INIT;

static BOOL send_status_change(UINT32 id, REDIR_SCARDCONTEXT hContext, DWORD timeout,
                               SMARTCARD_OPERATION* op)
{
	states[id].szReader = reader;
	states[id].dwCurrentState = SCARD_STATE_UNAWARE;
	op->ioControlCode = SCARD_IOCTL_GETSTATUSCHANGEW;
	op->call.getStatusChangeW.handles.hContext = hContext;
	op->call.getStatusChangeW.dwTimeOut = timeout;
	op->call.getStatusChangeW.cReaders = 1;
	op->call.getStatusChangeW.rgReaderStates = &states[id];
	return send_irp(id, op);
}

static BOOL expect(const char* name, UINT32 id, SMARTCARD_OPERATION* op, LONG expected)
{
	if (WaitForSingleObject(done[id], 5000) != WAIT_OBJECT_0)
	{
		printf("%s: no answer after 5 s\n", name);
		return FALSE;
	}
	const LONG rc = irp_result(id, op);
	if (rc != expected)
	{
		printf("%s: got %s, expected %s\n", name, SCardGetErrorString(rc),
		       SCardGetErrorString(expected));
		return FALSE;
	}
	return TRUE;
}

int TestSmartcardQueuedCancel(int argc, char* argv[])
{
	WINPR_UNUSED(argc);
	WINPR_UNUSED(argv);

	PDEVICE_SERVICE_ENTRY entry =
	    WINPR_FUNC_PTR_CAST(freerdp_channels_load_static_addin_entry("smartcard", nullptr, nullptr,
	                                                                 FREERDP_ADDIN_CHANNEL_DEVICE),
	                        PDEVICE_SERVICE_ENTRY);
	if (!entry)
		return -1;

	freerdp* instance = freerdp_new();
	if (!instance || !freerdp_context_new(instance) ||
	    !freerdp_settings_set_bool(instance->context->settings, FreeRDP_SmartcardEmulation, TRUE))
		return -1;

	RDPDR_DEVICE rdpdrDevice = { .Type = RDPDR_DTYP_SMARTCARD };
	DEVICE_SERVICE_ENTRY_POINTS points = { .RegisterDevice = register_device,
		                                   .device = &rdpdrDevice,
		                                   .rdpcontext = instance->context };
	if (entry(&points) != CHANNEL_RC_OK || !device)
		return -1;

	SMARTCARD_OPERATION establish = { .ioControlCode = SCARD_IOCTL_ESTABLISHCONTEXT };
	establish.call.establishContext.dwScope = SCARD_SCOPE_SYSTEM;
	if (!send_irp(IRP_ESTABLISH, &establish) ||
	    !expect("EstablishContext", IRP_ESTABLISH, &establish, SCARD_S_SUCCESS))
		return -1;
	const REDIR_SCARDCONTEXT hContext = establish.ret.establishContext.hContext;

	/* one call waiting, a second one queued behind it for the same context */
	SMARTCARD_OPERATION running = WINPR_C_ARRAY_INIT;
	SMARTCARD_OPERATION queued = WINPR_C_ARRAY_INIT;
	if (!send_status_change(IRP_RUNNING, hContext, INFINITE, &running))
		return -1;
	Sleep(300);
	if (!send_status_change(IRP_QUEUED, hContext, INFINITE, &queued))
		return -1;

	SMARTCARD_OPERATION cancel = { .ioControlCode = SCARD_IOCTL_CANCEL };
	cancel.call.context.handles.hContext = hContext;
	if (!send_irp(IRP_CANCEL, &cancel) || !expect("Cancel", IRP_CANCEL, &cancel, SCARD_S_SUCCESS))
		return -1;

	BOOL ok = expect("GetStatusChange running at the cancel", IRP_RUNNING, &running,
	                 SCARD_E_CANCELLED);
	ok &= expect("GetStatusChange queued at the cancel", IRP_QUEUED, &queued, SCARD_E_CANCELLED);
	if (!ok)
		return -1;

	/* a call sent after the cancel is not cancelled */
	SMARTCARD_OPERATION after = WINPR_C_ARRAY_INIT;
	if (!send_status_change(IRP_AFTER, hContext, 300, &after) ||
	    !expect("GetStatusChange sent after the cancel", IRP_AFTER, &after, SCARD_E_TIMEOUT))
		return -1;

	SMARTCARD_OPERATION release = { .ioControlCode = SCARD_IOCTL_RELEASECONTEXT };
	release.call.context.handles.hContext = hContext;
	if (!send_irp(IRP_RELEASE, &release) ||
	    !expect("ReleaseContext", IRP_RELEASE, &release, SCARD_S_SUCCESS))
		return -1;

	for (size_t x = 0; x < IRP_COUNT; x++)
	{
		if (completed[x])
			(void)irp_discard(completed[x]);
		(void)CloseHandle(done[x]);
	}
	(void)device->Free(device);
	freerdp_context_free(instance);
	freerdp_free(instance);
	return 0;
}
