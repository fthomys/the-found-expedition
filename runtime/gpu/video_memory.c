#include "video_memory.h"

#ifdef _WIN32

#define COBJMACROS
#include <dxgi1_4.h>

/* Windows counts per program and card, whether it draws with Direct3D or Vulkan. */
uint64_t video_memory_used(void)
{
    enum { MOST = 8 };
    static IDXGIAdapter3 *adapters[MOST];
    static int count = -1;
    uint64_t used = 0;

    if (count < 0) {
        IDXGIFactory1 *factory;
        IDXGIAdapter1 *adapter;

        count = 0;
        if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory1, (void **)&factory)))
            return 0;
        for (UINT i = 0; count < MOST && SUCCEEDED(IDXGIFactory1_EnumAdapters1(factory, i, &adapter)); i++) {
            if (SUCCEEDED(IDXGIAdapter1_QueryInterface(adapter, &IID_IDXGIAdapter3, (void **)&adapters[count])))
                count++;
            IDXGIAdapter1_Release(adapter);
        }
        IDXGIFactory1_Release(factory);
    }
    /* The card the game draws on is the one it has the most on. */
    for (int i = 0; i < count; i++) {
        DXGI_QUERY_VIDEO_MEMORY_INFO info;

        if (SUCCEEDED(IDXGIAdapter3_QueryVideoMemoryInfo(adapters[i], 0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))
            && info.CurrentUsage > used)
            used = info.CurrentUsage;
    }
    return used;
}

#else

uint64_t video_memory_used(void)
{
    return 0;
}

#endif
