// Win32 软件设备 API 的回调需要位于可加载的原生模块中。父进程每次只发起一次创建。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// 目前的 MinGW-w64 缺少 swdevicedef.h，按 Windows SDK 的 SW_DEVICE_CREATE_INFO 声明 ABI。
typedef struct {
    ULONG cbSize;
    PCWSTR instanceId, hardwareIds, compatibleIds;
    const GUID *container;
    ULONG flags;
    PCWSTR description, location;
    const SECURITY_DESCRIPTOR *security;
} CreateInfo;

_Static_assert(sizeof(CreateInfo) == 72, "Only x64 is supported");

typedef void(CALLBACK *Created)(HANDLE, HRESULT, void *, PCWSTR);
__declspec(dllimport) HRESULT WINAPI SwDeviceCreate(PCWSTR, PCWSTR, const CreateInfo *, ULONG, const void *,
                                                    Created, void *, HANDLE *);
__declspec(dllimport) void WINAPI SwDeviceClose(HANDLE);

static HANDLE ready;
static HRESULT creation;

static void CALLBACK on_created(HANDLE device, HRESULT status, void *context, PCWSTR instance) {
    (void)device;
    (void)context;
    creation = status;
    if (SUCCEEDED(status) && (!instance || lstrcmpiW(instance, L"SWD\\NUMPADR3\\LCD") != 0)) {
        creation = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    }
    SetEvent(ready);
}

__declspec(dllexport) HRESULT WINAPI StartMonitor(HANDLE *output) {
    if (ready || !output)
        return E_INVALIDARG;
    *output = NULL;
    ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!ready)
        return HRESULT_FROM_WIN32(GetLastError());
    const CreateInfo info = {.cbSize = sizeof(CreateInfo),
                             .instanceId = L"LCD",
                             .hardwareIds = L"MttVDD\0",
                             .flags = 1 | 8, // Removable | DriverRequired
                             .description = L"NUMPAD R3 Display"};
    HANDLE device = NULL;
    HRESULT hr = SwDeviceCreate(L"NUMPADR3", L"HTREE\\ROOT\\0", &info, 0, NULL, on_created, NULL, &device);
    if (SUCCEEDED(hr)) {
        hr = WaitForSingleObject(ready, 15000) == WAIT_OBJECT_0 ? creation
                                                                : HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        if (SUCCEEDED(hr))
            *output = device;
        else
            SwDeviceClose(device);
    }
    // 超时时回调仍可能到达；进程退出时一并回收事件，不让回调访问已失效的句柄。
    return hr;
}
