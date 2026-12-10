// Objeto COM falso para IPCNet.IpcClient (ipccl.dll, interface IManagedInterface, dual/IDispatch).
// O ShareK distribui atualizações entre gabinetes; aqui tudo responde "ocioso".
#include "hook.h"
#include <oleauto.h>

typedef struct { void **vtbl; LONG ref; } Obj;

static HRESULT __stdcall QI(Obj *t, REFIID iid, void **o) { *o = t; InterlockedIncrement(&t->ref); return S_OK; }
static ULONG __stdcall AddRef(Obj *t) { return InterlockedIncrement(&t->ref); }
static ULONG __stdcall Release(Obj *t) { return InterlockedDecrement(&t->ref); }
static HRESULT __stdcall GetTypeInfoCount(Obj *t, UINT *n) { if (n) *n = 0; return S_OK; }
static HRESULT __stdcall GetTypeInfo(Obj *t, UINT a, LCID b, void **c) { return E_NOTIMPL; }
static HRESULT __stdcall GetIDsOfNames(Obj *t, REFIID a, LPOLESTR *b, UINT c, LCID d, DISPID *e) { return E_NOTIMPL; }
static HRESULT __stdcall Invoke(Obj *t, DISPID a, REFIID b, LCID c, WORD d, void *e, void *f, void *g, UINT *h) { return E_NOTIMPL; }

static int16_t vals[64];   // armazena os valores Set*/Get* por índice de método

#define M0(name) static HRESULT __stdcall name(Obj *t) { return S_OK; }
#define MGET(name, idx, T) static HRESULT __stdcall name(Obj *t, T *r) { if (r) *r = (T)vals[idx]; return S_OK; }
#define MSET(name, idx, T) static HRESULT __stdcall name(Obj *t, T v) { vals[idx] = (int16_t)v; return S_OK; }
#define MSK(name) static HRESULT __stdcall name(Obj *t, BSTR a, BSTR b, BSTR c, BSTR d) { hlog("IPC: " #name); return S_OK; }
#define MSTR(name) static HRESULT __stdcall name(Obj *t, BSTR *r) { if (r) *r = SysAllocString(L""); return S_OK; }

static HRESULT __stdcall StartIpcClient(Obj *t) { hlog("IPC: StartIpcClient"); return S_OK; }
M0(EndIpcClient)
MGET(GetIpcProcessState, 0, int) MSET(SetIpcProcessState, 0, int)
MGET(GetExecCommandResult, 1, int) MSET(SetExecCommandResult, 1, int)
MSK(SK_Unknown) MSK(SK_ExitServerApp) MSK(SK_CheckMasterSlave) MSK(SK_DownloadZip_Full) MSK(SK_DownloadZip_Div)
MSK(SK_TransferFile_Div) MSK(SK_CheckSum_MD5) MSK(SK_DecompressZip) MSK(SK_Pause_DownloadZip) MSK(SK_Resume_DownloadZip)
MSK(SK_Enable_StopAll) MSK(SK_Disable_StopAll)
MSTR(DequeueErrorLog) MSTR(PeekErrorLog)
MGET(GetDownloadFileTotalSize, 2, UINT) MSET(SetDownloadFileTotalSize, 2, UINT)
MGET(GetDownloadFileMiddleSize, 3, UINT) MSET(SetDownloadFileMiddleSize, 3, UINT)
MGET(GetWaitTransferFlag, 4, short) MSET(SetWaitTransferFlag, 4, short)
MGET(GetProcessRebootFlag, 5, short) MSET(SetProcessRebootFlag, 5, short)
MGET(GetDistributeFuncStatusCode, 6, short) MSET(SetDistributeFuncStatusCode, 6, short)
MGET(GetDownloadingVersion, 7, short) MSET(SetDownloadingVersion, 7, short)
MGET(GetDownloadRate, 8, short) MSET(SetDownloadRate, 8, short)
MGET(GetMasterFlag, 9, short) MSET(SetMasterFlag, 9, short)
MGET(GetMasterDownloadRate, 10, short) MSET(SetMasterDownloadRate, 10, short)
MGET(GetPcbId, 11, short) MSET(SetPcbId, 11, short)
MGET(GetContinuousMasterConnectMissNum, 12, short) MSET(SetContinuousMasterConnectMissNum, 12, short)
MGET(GetAbnormalityAlreadyFlag, 13, short) MSET(SetAbnormalityAlreadyFlag, 13, short)
MGET(GetCompleteCheckSumFlag, 14, short) MSET(SetCompleteCheckSumFlag, 14, short)
MGET(GetMasterCompleteCheckSumFlag, 15, short) MSET(SetMasterCompleteCheckSumFlag, 15, short)
MGET(GetMasterCompleteDownloadVersion, 16, short) MSET(SetMasterCompleteDownloadVersion, 16, short)
MGET(GetMasterEnableFileDownloadFlag, 17, short) MSET(SetMasterEnableFileDownloadFlag, 17, short)
static HRESULT __stdcall set_RemoteObj(Obj *t, void *o) { return S_OK; }
static HRESULT __stdcall get_RemoteObj(Obj *t, void **o) { if (o) *o = NULL; return S_OK; }

static void *vt[] = {
    QI, AddRef, Release, GetTypeInfoCount, GetTypeInfo, GetIDsOfNames, Invoke,
    StartIpcClient, EndIpcClient, GetIpcProcessState, SetIpcProcessState, GetExecCommandResult, SetExecCommandResult,
    SK_Unknown, SK_ExitServerApp, SK_CheckMasterSlave, SK_DownloadZip_Full, SK_DownloadZip_Div, SK_TransferFile_Div,
    SK_CheckSum_MD5, SK_DecompressZip, SK_Pause_DownloadZip, SK_Resume_DownloadZip, SK_Enable_StopAll, SK_Disable_StopAll,
    DequeueErrorLog, PeekErrorLog,
    GetDownloadFileTotalSize, SetDownloadFileTotalSize, GetDownloadFileMiddleSize, SetDownloadFileMiddleSize,
    GetWaitTransferFlag, SetWaitTransferFlag, GetProcessRebootFlag, SetProcessRebootFlag,
    GetDistributeFuncStatusCode, SetDistributeFuncStatusCode, GetDownloadingVersion, SetDownloadingVersion,
    GetDownloadRate, SetDownloadRate, GetMasterFlag, SetMasterFlag, GetMasterDownloadRate, SetMasterDownloadRate,
    GetPcbId, SetPcbId, GetContinuousMasterConnectMissNum, SetContinuousMasterConnectMissNum,
    GetAbnormalityAlreadyFlag, SetAbnormalityAlreadyFlag, GetCompleteCheckSumFlag, SetCompleteCheckSumFlag,
    GetMasterCompleteCheckSumFlag, SetMasterCompleteCheckSumFlag, GetMasterCompleteDownloadVersion, SetMasterCompleteDownloadVersion,
    GetMasterEnableFileDownloadFlag, SetMasterEnableFileDownloadFlag, set_RemoteObj, get_RemoteObj,
};
_Static_assert(sizeof vt / sizeof vt[0] == 7 + 54, "vtable IManagedInterface");

static Obj obj = { vt, 1 };
void *ipc_create(void) { InterlockedIncrement(&obj.ref); return &obj; }
