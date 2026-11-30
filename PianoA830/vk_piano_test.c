#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "src/adreno830/NativeAdrenoABI.h"

#define IOCTL_PIANO_A830(m) (((0x22u) << 16) | ((0x800u + (m)) << 2))

typedef uint32_t VkFlags;
typedef uint32_t VkResult;
typedef uint64_t VkDeviceSize;
typedef void *VkInstance;
typedef void *VkPhysicalDevice;
typedef void *VkDevice;
typedef void *VkQueue;
typedef uint64_t VkBuffer;
typedef uint64_t VkDeviceMemory;
typedef uint64_t VkCommandPool;
typedef void *VkCommandBuffer;
typedef void (*PFN_vkVoidFunction)(void);
typedef PFN_vkVoidFunction (*PFN_vkGetInstanceProcAddr)(VkInstance, const char *);

static FILE *g_vklog = NULL;
#define LOGP(...) do { printf(__VA_ARGS__); fflush(stdout); if (g_vklog) { fprintf(g_vklog, __VA_ARGS__); fflush(g_vklog); } } while (0)

typedef struct {
    uint32_t sType;
    const void *pNext;
    const char *pApplicationName;
    uint32_t applicationVersion;
    const char *pEngineName;
    uint32_t engineVersion;
    uint32_t apiVersion;
} VkApplicationInfo;

typedef struct {
    uint32_t sType;
    const void *pNext;
    VkFlags flags;
    const VkApplicationInfo *pApplicationInfo;
    uint32_t enabledLayerCount;
    const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char *const *ppEnabledExtensionNames;
} VkInstanceCreateInfo;

typedef struct {
    uint32_t apiVersion;
    uint32_t driverVersion;
    uint32_t vendorID;
    uint32_t deviceID;
    uint32_t deviceType;
    char deviceName[256];
    uint8_t pipelineCacheUUID[16];
    uint8_t limits[512];
    uint8_t sparseProperties[20];
} VkPhysicalDeviceProperties;

typedef struct {
    uint32_t sType;
    const void *pNext;
    VkFlags flags;
    uint32_t queueFamilyIndex;
    uint32_t queueCount;
    const float *pQueuePriorities;
} VkDeviceQueueCreateInfo;

typedef struct {
    uint32_t sType;
    const void *pNext;
    VkFlags flags;
    uint32_t queueCreateInfoCount;
    const VkDeviceQueueCreateInfo *pQueueCreateInfos;
    uint32_t enabledLayerCount;
    const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char *const *ppEnabledExtensionNames;
    const void *pEnabledFeatures;
} VkDeviceCreateInfo;

typedef struct {
    uint32_t sType;
    const void *pNext;
    VkFlags flags;
    VkDeviceSize size;
    VkFlags usage;
    uint32_t sharingMode;
    uint32_t queueFamilyIndexCount;
    const uint32_t *pQueueFamilyIndices;
} VkBufferCreateInfo;

typedef struct {
    VkDeviceSize size;
    VkDeviceSize alignment;
    uint32_t memoryTypeBits;
} VkMemoryRequirements;

typedef struct {
    uint32_t sType;
    const void *pNext;
    VkDeviceSize allocationSize;
    uint32_t memoryTypeIndex;
} VkMemoryAllocateInfo;

typedef struct {
    uint32_t sType;
    const void *pNext;
    VkFlags flags;
    uint32_t queueFamilyIndex;
} VkCommandPoolCreateInfo;

typedef struct {
    uint32_t sType;
    const void *pNext;
    VkCommandPool commandPool;
    uint32_t level;
    uint32_t commandBufferCount;
} VkCommandBufferAllocateInfo;

typedef struct {
    uint32_t sType;
    const void *pNext;
    VkFlags flags;
    const void *pInheritanceInfo;
} VkCommandBufferBeginInfo;

typedef struct {
    uint32_t sType;
    const void *pNext;
    uint32_t waitSemaphoreCount;
    const void *pWaitSemaphores;
    const void *pWaitDstStageMask;
    uint32_t commandBufferCount;
    const VkCommandBuffer *pCommandBuffers;
    uint32_t signalSemaphoreCount;
    const void *pSignalSemaphores;
} VkSubmitInfo;

int main(void) {
    g_vklog = fopen("C:\\PianoTest\\vk_log.txt", "w");
    LOGP("=== PianoA830 KMD Direct Probe ===\n");
    HANDLE h = CreateFileW(L"\\\\.\\PianoA830", GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        LOGP("Open \\\\.\\PianoA830 failed: err=%lu\n", GetLastError());
    } else {
        struct NativeAdrenoAbiParams params = { .abi_version = NativeAdrenoAbiVersion };
        DWORD bytes = 0;
        if (DeviceIoControl(h, IOCTL_PIANO_A830(NativeAdrenoMethodQuery),
                            &params, sizeof(params), &params, sizeof(params), &bytes, NULL)) {
            LOGP("KMD ABI v%u: input_bits=%u output_bits=%u flags=0x%x max_bo=%llu MiB\n",
                   params.abi_version, params.input_bits, params.output_bits, params.flags,
                   (unsigned long long)(params.max_bo_bytes >> 20));
        }
        struct NativeAdrenoAbiDeviceInfo info = {0};
        if (DeviceIoControl(h, IOCTL_PIANO_A830(NativeAdrenoMethodGetDeviceInfo),
                            NULL, 0, &info, sizeof(info), &bytes, NULL)) {
            LOGP("KMD DeviceInfo: chip_id=0x%08x gmem=%u KiB gmem_base=0x%llx va=[0x%llx..+0x%llx] ubwc=%u flags=0x%x\n",
                   info.chip_id, info.gmem_bytes >> 10, (unsigned long long)info.gmem_base,
                   (unsigned long long)info.va_start, (unsigned long long)info.va_size,
                   info.ubwc_version, info.flags);
        }
        CloseHandle(h);
    }

    LOGP("\n=== Turnip (vulkan_freedreno) Probe ===\n");
    HMODULE dll = LoadLibraryW(L"vulkan_freedreno.dll");
    if (!dll) dll = LoadLibraryW(L"libvulkan_freedreno.dll");
    if (!dll) {
        LOGP("LoadLibrary(vulkan_freedreno.dll) failed: err=%lu\n", GetLastError());
        if (g_vklog) fclose(g_vklog);
        getchar();
        return 1;
    }
    PFN_vkGetInstanceProcAddr pGipa =
        (PFN_vkGetInstanceProcAddr)GetProcAddress(dll, "vk_icdGetInstanceProcAddr");
    if (!pGipa) {
        LOGP("Missing vk_icdGetInstanceProcAddr\n");
        if (g_vklog) fclose(g_vklog);
        getchar();
        return 1;
    }

    typedef VkResult (*PFN_vkCreateInstance)(const VkInstanceCreateInfo *, const void *, VkInstance *);
    typedef VkResult (*PFN_vkEnumeratePhysicalDevices)(VkInstance, uint32_t *, VkPhysicalDevice *);
    typedef void (*PFN_vkGetPhysicalDeviceProperties)(VkPhysicalDevice, VkPhysicalDeviceProperties *);
    typedef VkResult (*PFN_vkCreateDevice)(VkPhysicalDevice, const VkDeviceCreateInfo *, const void *, VkDevice *);
    typedef void (*PFN_vkGetDeviceQueue)(VkDevice, uint32_t, uint32_t, VkQueue *);
    typedef VkResult (*PFN_vkCreateBuffer)(VkDevice, const VkBufferCreateInfo *, const void *, VkBuffer *);
    typedef void (*PFN_vkGetBufferMemoryRequirements)(VkDevice, VkBuffer, VkMemoryRequirements *);
    typedef VkResult (*PFN_vkAllocateMemory)(VkDevice, const VkMemoryAllocateInfo *, const void *, VkDeviceMemory *);
    typedef VkResult (*PFN_vkBindBufferMemory)(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize);
    typedef VkResult (*PFN_vkMapMemory)(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void **);
    typedef VkResult (*PFN_vkCreateCommandPool)(VkDevice, const VkCommandPoolCreateInfo *, const void *, VkCommandPool *);
    typedef VkResult (*PFN_vkAllocateCommandBuffers)(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
    typedef VkResult (*PFN_vkBeginCommandBuffer)(VkCommandBuffer, const VkCommandBufferBeginInfo *);
    typedef void (*PFN_vkCmdFillBuffer)(VkCommandBuffer, VkBuffer, VkDeviceSize, VkDeviceSize, uint32_t);
    typedef VkResult (*PFN_vkEndCommandBuffer)(VkCommandBuffer);
    typedef VkResult (*PFN_vkQueueSubmit)(VkQueue, uint32_t, const VkSubmitInfo *, uint64_t);
    typedef VkResult (*PFN_vkQueueWaitIdle)(VkQueue);
    typedef void (*PFN_vkDestroyDevice)(VkDevice, const void *);
    typedef void (*PFN_vkDestroyInstance)(VkInstance, const void *);

    PFN_vkCreateInstance pCreateInstance = (PFN_vkCreateInstance)pGipa(NULL, "vkCreateInstance");
    VkApplicationInfo app = { .sType = 0, .pApplicationName = "vk_piano_test", .apiVersion = (1 << 22) | (3 << 12) };
    VkInstanceCreateInfo ici = { .sType = 1, .pApplicationInfo = &app };
    VkInstance inst = NULL;
    VkResult r = pCreateInstance(&ici, NULL, &inst);
    LOGP("vkCreateInstance -> %u\n", r);
    if (r != 0) goto done;

    {
        PFN_vkEnumeratePhysicalDevices pEnum = (PFN_vkEnumeratePhysicalDevices)pGipa(inst, "vkEnumeratePhysicalDevices");
        PFN_vkGetPhysicalDeviceProperties pProps = (PFN_vkGetPhysicalDeviceProperties)pGipa(inst, "vkGetPhysicalDeviceProperties");
        PFN_vkCreateDevice pCreateDev = (PFN_vkCreateDevice)pGipa(inst, "vkCreateDevice");
        PFN_vkGetDeviceQueue pGetQueue = (PFN_vkGetDeviceQueue)pGipa(inst, "vkGetDeviceQueue");
        PFN_vkCreateBuffer pCreateBuf = (PFN_vkCreateBuffer)pGipa(inst, "vkCreateBuffer");
        PFN_vkGetBufferMemoryRequirements pGetBufReq = (PFN_vkGetBufferMemoryRequirements)pGipa(inst, "vkGetBufferMemoryRequirements");
        PFN_vkAllocateMemory pAllocMem = (PFN_vkAllocateMemory)pGipa(inst, "vkAllocateMemory");
        PFN_vkBindBufferMemory pBindBuf = (PFN_vkBindBufferMemory)pGipa(inst, "vkBindBufferMemory");
        PFN_vkMapMemory pMapMem = (PFN_vkMapMemory)pGipa(inst, "vkMapMemory");
        PFN_vkCreateCommandPool pCreatePool = (PFN_vkCreateCommandPool)pGipa(inst, "vkCreateCommandPool");
        PFN_vkAllocateCommandBuffers pAllocCmd = (PFN_vkAllocateCommandBuffers)pGipa(inst, "vkAllocateCommandBuffers");
        PFN_vkBeginCommandBuffer pBeginCmd = (PFN_vkBeginCommandBuffer)pGipa(inst, "vkBeginCommandBuffer");
        PFN_vkCmdFillBuffer pFillBuf = (PFN_vkCmdFillBuffer)pGipa(inst, "vkCmdFillBuffer");
        PFN_vkEndCommandBuffer pEndCmd = (PFN_vkEndCommandBuffer)pGipa(inst, "vkEndCommandBuffer");
        PFN_vkQueueSubmit pSubmit = (PFN_vkQueueSubmit)pGipa(inst, "vkQueueSubmit");
        PFN_vkQueueWaitIdle pWaitIdle = (PFN_vkQueueWaitIdle)pGipa(inst, "vkQueueWaitIdle");
        PFN_vkDestroyDevice pDestroyDev = (PFN_vkDestroyDevice)pGipa(inst, "vkDestroyDevice");
        PFN_vkDestroyInstance pDestroyInst = (PFN_vkDestroyInstance)pGipa(inst, "vkDestroyInstance");

        uint32_t count = 0;
        r = pEnum(inst, &count, NULL);
        LOGP("vkEnumeratePhysicalDevices count=%u (r=%u)\n", count, r);
        if (count > 0) {
            VkPhysicalDevice phys = NULL;
            uint32_t one = 1;
            r = pEnum(inst, &one, &phys);
            VkPhysicalDeviceProperties props = {0};
            pProps(phys, &props);
            LOGP("GPU[0]: '%s' vendor=0x%04x device=0x%04x api=%u.%u.%u driver=0x%x\n",
                   props.deviceName, props.vendorID, props.deviceID,
                   props.apiVersion >> 22, (props.apiVersion >> 12) & 0x3ff, props.apiVersion & 0xfff,
                   props.driverVersion);

            float prio = 1.0f;
            VkDeviceQueueCreateInfo qci = { .sType = 2, .queueFamilyIndex = 0, .queueCount = 1, .pQueuePriorities = &prio };
            VkDeviceCreateInfo dci = { .sType = 3, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci };
            VkDevice dev = NULL;
            r = pCreateDev(phys, &dci, NULL, &dev);
            LOGP("vkCreateDevice -> %u\n", r);
            if (r == 0 && dev) {
                VkQueue q = NULL;
                pGetQueue(dev, 0, 0, &q);

                VkBufferCreateInfo bci = { .sType = 12, .size = 4096, .usage = 0x3 /* TRANSFER_SRC | TRANSFER_DST */ };
                VkBuffer buf = 0;
                r = pCreateBuf(dev, &bci, NULL, &buf);
                VkMemoryRequirements req = {0};
                pGetBufReq(dev, buf, &req);
                VkMemoryAllocateInfo mai = { .sType = 5, .allocationSize = req.size, .memoryTypeIndex = 0 };
                VkDeviceMemory mem = 0;
                r = pAllocMem(dev, &mai, NULL, &mem);
                r = pBindBuf(dev, buf, mem, 0);
                void *ptr = NULL;
                r = pMapMem(dev, mem, 0, 4096, 0, &ptr);
                if (ptr) memset(ptr, 0x11, 4096);

                VkCommandPoolCreateInfo cpci = { .sType = 39, .queueFamilyIndex = 0 };
                VkCommandPool pool = 0;
                pCreatePool(dev, &cpci, NULL, &pool);
                VkCommandBufferAllocateInfo cbai = { .sType = 40, .commandPool = pool, .level = 0, .commandBufferCount = 1 };
                VkCommandBuffer cmd = NULL;
                pAllocCmd(dev, &cbai, &cmd);
                VkCommandBufferBeginInfo cbbi = { .sType = 42, .flags = 1 };
                pBeginCmd(cmd, &cbbi);
                pFillBuf(cmd, buf, 0, 256, 0xCAFEBABEu);
                pEndCmd(cmd);

                VkSubmitInfo si = { .sType = 4, .commandBufferCount = 1, .pCommandBuffers = &cmd };
                r = pSubmit(q, 1, &si, 0);
                LOGP("vkQueueSubmit(vkCmdFillBuffer) -> %u\n", r);
                r = pWaitIdle(q);
                LOGP("vkQueueWaitIdle -> %u\n", r);
                if (ptr) {
                    uint32_t *w = (uint32_t *)ptr;
                    LOGP("Buffer[0..3]: 0x%08x 0x%08x 0x%08x 0x%08x (expect 0xcafebabe)\n",
                         w[0], w[1], w[2], w[3]);
                }
                pDestroyDev(dev, NULL);
            }
        }
        pDestroyInst(inst, NULL);
    }

done:
    FreeLibrary(dll);
    if (g_vklog) fclose(g_vklog);
    printf("\nPress Enter to exit...\n");
    getchar();
    return 0;
}
