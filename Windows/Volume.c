/**
 * Windows 默认音频输出观察模块。仅订阅主音量与默认设备变化，
 * COM 回调只投递窗口消息，所有订阅和释放都在宿主线程完成。
 */
#define COBJMACROS
#include "Desktop.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>

/** 系统音频设备枚举器类标识。 */
static const CLSID devicesClass = {0xbcde0395, 0xe52f, 0x467c, {0x8e,0x3d,0xc4,0x57,0x92,0x91,0x69,0x2e}};
/** 查询默认播放设备使用的接口。 */
static const IID devicesIID = {0xa95664d2, 0x9614, 0x4f35, {0xa7,0x46,0xde,0x8d,0xb6,0x36,0x17,0xe6}};
/** 默认设备主音量控制接口，仅订阅变化。 */
static const IID outputIID = {0x5cdf2c82, 0x841e, 0x4546, {0x97,0x22,0x0c,0xf7,0x40,0x78,0x22,0x9a}};
/** 音量通知接收接口。 */
static const IID volumeIID = {0x657804fa, 0xd6ad, 0x4496, {0x8a,0x60,0x35,0x27,0x52,0xaf,0x4f,0x89}};
/** 默认输出路由变化接收接口。 */
static const IID routeIID = {0x7991eec9, 0x7e89, 0x4d85, {0x83,0x90,0x6c,0x70,0x3c,0xec,0x60,0xc0}};

/** 主线程持有的设备枚举器。 */
static IMMDeviceEnumerator *devices;
/** 只在成功注册音量回调后保留的设备。 */
static IAudioEndpointVolume *output;
/** 跨线程读写的消息目的窗口，暂停时立即置空。 */
static PVOID volatile destination;
/** 静态音量通知对象由进程持有一个基础引用。 */
static LONG volumeRefs = 1;
/** 静态设备通知对象由进程持有一个基础引用。 */
static LONG routeRefs = 1;

/** 将设备线程的变化异步提交给界面线程，不阻塞系统音频服务。 */
static void notify(UINT message) {
    // 解除监听后的迟到事件没有目的窗口。
    HWND target = (HWND)InterlockedCompareExchangePointer(&destination, NULL, NULL);
    if (target) PostMessageW(target, message, 0, 0);
}

/** 增加音量观察对象的系统引用。 */
static ULONG STDMETHODCALLTYPE volume_add(IAudioEndpointVolumeCallback *self) {
    // 观察对象与进程同寿命，不需要逐次分配。
    (void)self;
    return (ULONG)InterlockedIncrement(&volumeRefs);
}

/** 归还音量观察对象的系统引用。 */
static ULONG STDMETHODCALLTYPE volume_release(IAudioEndpointVolumeCallback *self) {
    // 允许设备回调与解绑并发结束。
    (void)self;
    return (ULONG)InterlockedDecrement(&volumeRefs);
}

/** 仅向音频服务暴露只读通知所需要的接口。 */
static HRESULT STDMETHODCALLTYPE volume_query(IAudioEndpointVolumeCallback *self, REFIID id, void **result) {
    // 查询成功后按 COM 约定交付独立引用。
    if (!result) return E_POINTER;
    *result = NULL;
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &volumeIID)) return E_NOINTERFACE;
    volume_add(self);
    *result = self;
    return S_OK;
}

/** 音量变化只触发一次动作请求，不保留音频数据。 */
static HRESULT STDMETHODCALLTYPE changed(IAudioEndpointVolumeCallback *self, PAUDIO_VOLUME_NOTIFICATION_DATA data) {
    // 声道数据不离开本次回调。
    (void)self;
    if (data) notify(CatVolumeEvent);
    return S_OK;
}

/** 增加默认设备路由观察对象的系统引用。 */
static ULONG STDMETHODCALLTYPE route_add(IMMNotificationClient *self) {
    // 与音量观察对象分开管理引用。
    (void)self;
    return (ULONG)InterlockedIncrement(&routeRefs);
}

/** 归还默认设备路由观察对象的引用。 */
static ULONG STDMETHODCALLTYPE route_release(IMMNotificationClient *self) {
    // 静态对象不会在回调线程中被释放。
    (void)self;
    return (ULONG)InterlockedDecrement(&routeRefs);
}

/** 只提供设备变化回调与基础对象接口。 */
static HRESULT STDMETHODCALLTYPE route_query(IMMNotificationClient *self, REFIID id, void **result) {
    // 返回前按 COM 约定增加引用。
    if (!result) return E_POINTER;
    *result = NULL;
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &routeIID)) return E_NOINTERFACE;
    route_add(self);
    *result = self;
    return S_OK;
}

/** 忽略未改变默认输出的设备上下线通知。 */
static HRESULT STDMETHODCALLTYPE endpoint_changed(IMMNotificationClient *self, LPCWSTR id) {
    // 等待默认输出通知再重建订阅。
    (void)self;
    (void)id;
    return S_OK;
}

/** 普通设备状态变化不触发猫咪叫声。 */
static HRESULT STDMETHODCALLTYPE device_state(IMMNotificationClient *self, LPCWSTR id, DWORD state) {
    // 复用非默认设备的忽略规则。
    (void)state;
    return endpoint_changed(self, id);
}

/** 忽略设备名称和格式等元数据变化。 */
static HRESULT STDMETHODCALLTYPE property_changed(IMMNotificationClient *self, LPCWSTR id, const PROPERTYKEY key) {
    // 只有主音量变化需要反馈。
    (void)key;
    return endpoint_changed(self, id);
}

/** 切换默认扬声器或耳机后重新绑定当前输出。 */
static HRESULT STDMETHODCALLTYPE route_changed(IMMNotificationClient *self, EDataFlow flow, ERole role, LPCWSTR id) {
    // 不观察录音和通信设备。
    (void)self;
    (void)id;
    if (flow == eRender && role == eConsole) notify(CatRouteEvent);
    return S_OK;
}

/** 音量回调的 C 接口方法表。 */
static IAudioEndpointVolumeCallbackVtbl volumeMethods = {volume_query, volume_add, volume_release, changed};
/** 唯一的音量回调对象。 */
static IAudioEndpointVolumeCallback volumeObserver = {&volumeMethods};
/** 设备通知的 C 接口方法表。 */
static IMMNotificationClientVtbl routeMethods = {
    route_query, route_add, route_release, device_state, endpoint_changed,
    endpoint_changed, route_changed, property_changed
};
/** 唯一的输出切换观察对象。 */
static IMMNotificationClient routeObserver = {&routeMethods};

/** 卸载当前音频设备和路由监听。 */
void volume_stop(void) {
    // 先关闭消息入口，再释放系统对回调的引用。
    InterlockedExchangePointer(&destination, NULL);
    if (output) {
        IAudioEndpointVolume_UnregisterControlChangeNotify(output, &volumeObserver);
        IAudioEndpointVolume_Release(output);
        output = NULL;
    }
    if (devices) {
        IMMDeviceEnumerator_UnregisterEndpointNotificationCallback(devices, &routeObserver);
        IMMDeviceEnumerator_Release(devices);
        devices = NULL;
    }
}

/** 只订阅当前默认输出，没有可用音频端点时继续响应鼠标。 */
void volume_start(HWND target) {
    // 设备切换时先撤销旧绑定，再读取系统正在使用的端点。
    volume_stop();
    if (FAILED(CoCreateInstance(&devicesClass, NULL, CLSCTX_INPROC_SERVER, &devicesIID, (void **)&devices))) return;
    InterlockedExchangePointer(&destination, target);
    IMMDeviceEnumerator_RegisterEndpointNotificationCallback(devices, &routeObserver);
    IMMDevice *device = NULL;
    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(devices, eRender, eConsole, &device))) return;
    IAudioEndpointVolume *candidate = NULL;
    HRESULT result = IMMDevice_Activate(device, &outputIID, CLSCTX_ALL, NULL, (void **)&candidate);
    IMMDevice_Release(device);
    if (FAILED(result)) return;
    if (SUCCEEDED(IAudioEndpointVolume_RegisterControlChangeNotify(candidate, &volumeObserver))) output = candidate;
    else IAudioEndpointVolume_Release(candidate);
}
