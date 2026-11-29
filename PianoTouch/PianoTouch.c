#include "win_kcompat.h"
#include "PaganiPeripherals.h"
#include "PeripheralIO.h"
#include "GeniSpi.h"
#include "NvtProtocol.h"
#include "NvtTouchCore.h"
#include "PianoTouchShared.h"

extern const unsigned char nvt_fw_csot[];
extern const unsigned int nvt_fw_csot_len;
extern const unsigned char nvt_fw_boe[];
extern const unsigned int nvt_fw_boe_len;

/* Driver globals */
static PDEVICE_OBJECT g_devObj = NULL;
static volatile int g_stop = 0;
static KSPIN_LOCK g_lock;
static PIANO_TOUCH_STATE g_state;
static size_t g_log_pos = 0;

/* Mapped MMIO regions */
static volatile uint32_t *g_gcc = NULL;
static volatile uint32_t *g_se = NULL;
static volatile uint32_t *g_wrapper = NULL;
static volatile uint32_t *g_smmu = NULL;
static volatile uint32_t *g_pins[6] = {NULL};
static uint32_t g_saved_pins[4] = {0};
static uint8_t *g_dma_virt = NULL;
static uint64_t g_dma_phys = 0;

/* Touch state */
static struct geni_spi g_spi;
static struct nvt_chip g_nvt;
static struct nvt_bus g_nvt_bus;
static struct nvt_fw g_nvt_fw;
static struct nvt_fw_info g_nvt_info;
static struct nvt_touch_core g_nvt_core;
static uint8_t *g_nvt_scratch = NULL;
static uint8_t *g_nvt_rx = NULL;
static uint8_t *g_nvt_frame = NULL;
static int16_t *g_nvt_matrix = NULL;
static int g_attn_seen = -1;
static unsigned g_nvt_counter = 0xffffffffu;

/* Tiny log helpers */
static void log_str(const char *s) {
    while (*s && g_log_pos + 1 < sizeof(g_state.log)) {
        g_state.log[g_log_pos++] = *s++;
    }
    g_state.log[g_log_pos] = '\0';
}

static void log_hex(uint32_t v) {
    static const char hex[] = "0123456789abcdef";
    char buf[11];
    buf[0] = '0'; buf[1] = 'x';
    for (int i = 0; i < 8; ++i) buf[2 + i] = hex[(v >> (28 - 4 * i)) & 0xf];
    buf[10] = '\0';
    log_str(buf);
}

static void log_line_hex(const char *msg, uint32_t val) {
    log_str(msg);
    log_hex(val);
    log_str("\r\n");
}

static void flush_log_to_disk(void) {
    UNICODE_STRING path;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    HANDLE hFile = NULL;
    RtlInitUnicodeString(&path, L"\\??\\C:\\PianoTouch.log");
    k_memset(&oa, 0, sizeof(oa));
    oa.Length = sizeof(oa);
    oa.ObjectName = &path;
    oa.Attributes = OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE;
    NTSTATUS st = ZwCreateFile(&hFile, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL,
                               0x80 /* FILE_ATTRIBUTE_NORMAL */, FILE_SHARE_READ | 0x2 /* FILE_SHARE_WRITE */,
                               FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (st == STATUS_SUCCESS && hFile) {
        ZwWriteFile(hFile, NULL, NULL, NULL, &iosb, g_state.log, (ULONG)g_log_pos, NULL, NULL);
        ZwClose(hFile);
    }
}

/* Delays */
static void delay_us_busy(unsigned us) {
    LARGE_INTEGER freq, t0, t1;
    t0 = KeQueryPerformanceCounter(&freq);
    if (freq.QuadPart <= 0) freq.QuadPart = 19200000LL;
    LONGLONG ticks = (freq.QuadPart * (LONGLONG)us + 999999LL) / 1000000LL;
    do {
        t1 = KeQueryPerformanceCounter(NULL);
    } while ((t1.QuadPart - t0.QuadPart) < ticks);
}

static void delay_ms(unsigned ms) {
    LARGE_INTEGER interval;
    interval.QuadPart = -10000LL * (LONGLONG)ms;
    KeDelayExecutionThread(0, 0, &interval);
}

/* MMIO helpers */
static volatile uint32_t *map_mmio(uint64_t phys, size_t size) {
    PHYSICAL_ADDRESS pa;
    pa.QuadPart = (LONGLONG)phys;
    return (volatile uint32_t *)MmMapIoSpace(pa, size, 0 /* MmNonCached */);
}

static uint32_t mmio_rd(void *ctx, uint32_t off) {
    volatile uint32_t *base = (volatile uint32_t *)ctx;
    uint32_t v = base[off / 4];
    __asm__ volatile("dsb sy" ::: "memory");
    return v;
}

static void mmio_wr(void *ctx, uint32_t off, uint32_t val) {
    volatile uint32_t *base = (volatile uint32_t *)ctx;
    base[off / 4] = val;
    __asm__ volatile("dsb sy" ::: "memory");
}

static void mmio_delay_us(void *ctx, unsigned us) {
    (void)ctx;
    delay_us_busy(us);
}

/* DMA cache maintenance */
static void dma_cache(void *bytes, size_t size, unsigned op) {
    uint64_t ctr;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    uintptr_t line = 4ULL << ((ctr >> 16) & 15);
    uintptr_t end = (uintptr_t)bytes + size;
    for (uintptr_t at = (uintptr_t)bytes & ~(line - 1); at < end; at += line) {
        if (op == 0) __asm__ volatile("dc cvac, %0" :: "r"(at) : "memory");
        else if (op == 1) __asm__ volatile("dc civac, %0" :: "r"(at) : "memory");
        else __asm__ volatile("dc ivac, %0" :: "r"(at) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}
static void dma_clean(void *c, void *p, size_t n) { (void)c; dma_cache(p, n, 0); }
static void dma_clean_inval(void *c, void *p, size_t n) { (void)c; dma_cache(p, n, 1); }
static void dma_inval(void *c, void *p, size_t n) { (void)c; dma_cache(p, n, 2); }

/* SMMU v2 takeover in C (port of SmmuTakeover.h) */
static unsigned smmu_addr_bits(unsigned code) {
    switch (code) {
        case 0: return 32; case 1: return 36; case 2: return 40;
        case 3: return 42; case 4: return 44; case 5: return 48;
        default: return 0;
    }
}

static int smmu_takeover(uint16_t stream, uint64_t dma, uint64_t bytes) {
    uint32_t idr0 = mmio_rd((void *)g_smmu, 0x20);
    uint32_t idr1 = mmio_rd((void *)g_smmu, 0x24);
    uint32_t idr2 = mmio_rd((void *)g_smmu, 0x28);
    unsigned count = idr0 & 255;
    unsigned banks = idr1 & 255;
    unsigned pages = 1U << (((idr1 >> 28) & 7) + 1);
    if (!(idr0 & (1U << 30)) || !(idr2 & (1U << 12))) return -1;
    for (unsigned s = 0; s <= 8; s += 4) {
        unsigned bits = smmu_addr_bits((idr2 >> s) & 15);
        if (!bits || !bytes || dma >= (1ULL << bits) || bytes > (1ULL << bits) - dma) return -2;
    }
    if ((idr1 >> 31) || !count || pages > 128 || banks < 2 || banks > 128 ||
        (pages + banks) * 4096 > PAGANI_TOUCH_SMMU_SIZE) return -3;
    if (count > 128) count = 128;

    unsigned chosen_slot = 0xffffffffu, chosen_bank = 0;
    int reuse = 0;
    for (unsigned attempt = 0; attempt < 8 && attempt + 1 < banks; ++attempt) {
        unsigned bank = banks - 1 - attempt;
        unsigned slot = 0xffffffffu;
        unsigned matches = 0;
        int ok = 1;
        int local_reuse = 0;
        for (unsigned i = 0; i < count; ++i) {
            uint32_t smr = mmio_rd((void *)g_smmu, 0x800 + 4 * i);
            if (!(smr & 0x80000000U)) {
                if (!matches && slot == 0xffffffffu) slot = i;
                continue;
            }
            uint32_t s2cr = mmio_rd((void *)g_smmu, 0xc00 + 4 * i);
            uint32_t mask = (smr >> 16) & 0x7fff;
            int match = (((smr ^ stream) & 0xffff & ~mask) == 0);
            int our_bank = (((s2cr >> 16) & 3) == 0) && ((s2cr & 255) == bank);
            if (match) {
                ++matches;
                if (matches > 1 || mask || !our_bank) { ok = 0; break; }
                local_reuse = 1;
                slot = i;
            } else if (our_bank) {
                ok = 0;
                break;
            }
        }
        if (!ok || slot == 0xffffffffu) continue;
        uint32_t sctlr = mmio_rd((void *)g_smmu, (pages + bank) * 4096);
        if ((sctlr & 1) || (local_reuse && (sctlr || mmio_rd((void *)g_smmu, 0x1000 + 4 * bank) != 0x10000 ||
            (mmio_rd((void *)g_smmu, 0x1800 + 4 * bank) & ~1U)))) continue;
        chosen_slot = slot;
        chosen_bank = bank;
        reuse = local_reuse;
        break;
    }
    if (chosen_slot == 0xffffffffu) return -4;

    unsigned cb = (pages + chosen_bank) * 4096;
    if (!reuse) mmio_wr((void *)g_smmu, cb, 0);
    if (mmio_rd((void *)g_smmu, cb) != 0) return -5;
    if (mmio_rd((void *)g_smmu, 0x1800 + 4 * chosen_bank) != 1)
        mmio_wr((void *)g_smmu, 0x1800 + 4 * chosen_bank, 1);
    if (!reuse) mmio_wr((void *)g_smmu, 0x1000 + 4 * chosen_bank, 0x10000);
    if (mmio_rd((void *)g_smmu, 0x1800 + 4 * chosen_bank) != 1 ||
        mmio_rd((void *)g_smmu, 0x1000 + 4 * chosen_bank) != 0x10000 ||
        mmio_rd((void *)g_smmu, cb) != 0) return -6;
    if (!reuse) {
        mmio_wr((void *)g_smmu, 0xc00 + 4 * chosen_slot, chosen_bank);
        if (mmio_rd((void *)g_smmu, 0xc00 + 4 * chosen_slot) != chosen_bank) return -7;
        mmio_wr((void *)g_smmu, 0x800 + 4 * chosen_slot, 0x80000000U | stream);
    }
    if (mmio_rd((void *)g_smmu, 0x800 + 4 * chosen_slot) != (0x80000000U | stream) ||
        mmio_rd((void *)g_smmu, 0xc00 + 4 * chosen_slot) != chosen_bank) return -8;

    mmio_wr((void *)g_smmu, 0x68, 0xffffffffU);
    mmio_wr((void *)g_smmu, 0x70, 0xffffffffU);
    for (unsigned n = 0; n < 10000; ++n) {
        if (!(mmio_rd((void *)g_smmu, 0x74) & 1)) return 0;
        delay_us_busy(10);
    }
    return -9;
}

static int nvt_xfer_cb(void *ctx, const uint8_t *tx, uint8_t *rx, size_t len) {
    (void)ctx;
    return geni_spi_transfer(&g_spi, tx, rx, len, 0);
}

static void nvt_delay_cb(void *ctx, unsigned ms) {
    (void)ctx;
    delay_ms(ms);
}

static int touch_init(void) {
    log_str("PianoTouch: init start\r\n");

    g_gcc = map_mmio(PAGANI_GCC_BASE, 0x60000);
    if (!g_gcc) { log_str("GCC map failed\r\n"); return -12; }

    struct peripheral_io gcc_io = {(void *)g_gcc, mmio_rd, mmio_wr, mmio_delay_us};
    struct sm8750_gcc_vote_report rep;
    k_memset(&rep, 0, sizeof(rep));
    int rc = sm8750_gcc_vote_set(&gcc_io, PAGANI_TOUCH_GCC_VOTE, SM8750_GCC_OWNER_TOUCH, &rep);
    log_line_hex("GCC vote after=", rep.after);
    if (rc) { log_line_hex("GCC vote rc=", (uint32_t)rc); return rc; }

    static const uint32_t branches[] = PAGANI_TOUCH_GCC_BRANCHES;
    for (unsigned i = 0; i < 5; ++i) {
        unsigned n = 0;
        for (; n < 200; ++n) {
            uint32_t v = mmio_rd((void *)g_gcc, branches[i]);
            if ((v & 2) || !(v & 0x80000000u)) break;
            delay_us_busy(1);
        }
        if (n == 200) { log_line_hex("GCC branch timeout=", branches[i]); return -110; }
    }

    g_se = map_mmio(PAGANI_TOUCH_SE, 0x4000);
    g_wrapper = map_mmio(PAGANI_TOUCH_WRAPPER, 0x1000);
    if (!g_se || !g_wrapper) { log_str("SE/Wrapper map failed\r\n"); return -12; }

    k_memset(&g_spi, 0, sizeof(g_spi));
    g_spi.se.ctx = (void *)g_se;
    g_spi.se.rd = mmio_rd;
    g_spi.se.wr = mmio_wr;
    g_spi.se.delay_us = mmio_delay_us;
    g_spi.wrapper.ctx = (void *)g_wrapper;
    g_spi.wrapper.rd = mmio_rd;
    g_spi.wrapper.wr = mmio_wr;
    g_spi.wrapper.delay_us = mmio_delay_us;

    rc = geni_spi_read_info(&g_spi);
    log_line_hex("GENI fw_rev=", g_spi.info.fw_revision);
    log_line_hex("GENI status=", g_spi.info.geni_status);
    log_line_hex("GENI if_disable=", g_spi.info.if_disable);
    if (rc) return rc;
    if (g_spi.info.protocol != GENI_PROTO_SPI) { log_str("GENI not SPI\r\n"); return GENI_ERR_PROTO; }
    if (g_spi.info.geni_status & (GENI_STATUS_M_ACTIVE | (1u << 12))) { log_str("GENI busy\r\n"); return -16; }

    g_spi.poll_only = 1;
    g_spi.poll_limit = 200000;

    if (g_spi.info.fifo_disabled) {
        const size_t bytes = 65536;
        PHYSICAL_ADDRESS lo, hi, bd;
        lo.QuadPart = 0;
        hi.QuadPart = 0x0000FFFFFFFFFFFFLL;
        bd.QuadPart = 0;
        g_dma_virt = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(2 * bytes, lo, hi, bd, 0 /* MmNonCached */);
        if (!g_dma_virt) {
            g_dma_virt = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(2 * bytes, lo, hi, bd, 1 /* MmCached */);
        }
        if (!g_dma_virt) { log_str("DMA alloc failed\r\n"); return -12; }
        k_memset(g_dma_virt, 0, 2 * bytes);
        dma_clean_inval(NULL, g_dma_virt, 2 * bytes);
        g_dma_phys = (uint64_t)MmGetPhysicalAddress(g_dma_virt).QuadPart;
        log_line_hex("DMA phys_lo=", (uint32_t)g_dma_phys);

        g_smmu = map_mmio(PAGANI_TOUCH_SMMU, PAGANI_TOUCH_SMMU_SIZE);
        if (!g_smmu) { log_str("SMMU map failed\r\n"); return -12; }
        rc = smmu_takeover(PAGANI_TOUCH_SMMU_SID, g_dma_phys, 2 * bytes);
        log_line_hex("SMMU takeover rc=", (uint32_t)rc);
        if (rc) return rc;

        g_spi.use_dma = 1;
        g_spi.poll_only = 2;
        g_spi.dma.clean = dma_clean;
        g_spi.dma.clean_inval = dma_clean_inval;
        g_spi.dma.inval = dma_inval;
        g_spi.dma.tx_virt = g_dma_virt;
        g_spi.dma.rx_virt = g_dma_virt + bytes;
        g_spi.dma.tx_phys = g_dma_phys;
        g_spi.dma.rx_phys = g_dma_phys + bytes;
        g_spi.dma.size = bytes;
    }

    rc = geni_spi_init(&g_spi);
    if (rc) { log_line_hex("geni_spi_init rc=", (uint32_t)rc); return rc; }
    rc = geni_spi_setup(&g_spi, 0, 0);
    if (rc) { log_line_hex("geni_spi_setup rc=", (uint32_t)rc); return rc; }
    rc = geni_spi_set_clock(&g_spi, PAGANI_TOUCH_HZ, PAGANI_TOUCH_HZ * PAGANI_TOUCH_CLK_DIV * g_spi.oversampling, 0);
    if (rc) { log_line_hex("geni_spi_set_clock rc=", (uint32_t)rc); return rc; }

    static const unsigned gpios[] = PAGANI_TOUCH_PINS;
    static const unsigned drives[] = PAGANI_TOUCH_DRIVES;
    for (unsigned i = 0; i < 4; ++i) {
        g_pins[i] = map_mmio(PAGANI_TLMM_GPIO(gpios[i]), 0x1000);
        if (!g_pins[i]) return -12;
        g_saved_pins[i] = mmio_rd((void *)g_pins[i], 0);
        mmio_wr((void *)g_pins[i], 0, (g_saved_pins[i] & ~0x3ffu) | (drives[i] << 6) | (PAGANI_TOUCH_SPI_FUNC << 2));
    }
    g_pins[5] = map_mmio(PAGANI_TLMM_GPIO(PAGANI_TOUCH_ATTN), 0x1000);
    if (!g_pins[5]) return -12;

    g_nvt_scratch = (uint8_t *)ExAllocatePoolWithTag(0, NVT_TRANSFER_LEN + 8, 'hctP');
    g_nvt_rx = (uint8_t *)ExAllocatePoolWithTag(0, NVT_READ_MAX + 2, 'hctP');
    g_nvt_frame = (uint8_t *)ExAllocatePoolWithTag(0, NVT_THP_FRAME_LEN, 'hctP');
    g_nvt_matrix = (int16_t *)ExAllocatePoolWithTag(0, NVT_NODES * sizeof(int16_t), 'hctP');
    if (!g_nvt_scratch || !g_nvt_rx || !g_nvt_frame || !g_nvt_matrix) return -12;

    k_memset(&g_nvt, 0, sizeof(g_nvt));
    g_nvt_bus.ctx = NULL;
    g_nvt_bus.xfer = nvt_xfer_cb;
    g_nvt_bus.delay_ms = nvt_delay_cb;
    g_nvt.bus = &g_nvt_bus;
    g_nvt.scratch = g_nvt_scratch;
    g_nvt.rxbuf = g_nvt_rx;

    rc = nvt_identify(&g_nvt);
    log_line_hex("nvt_identify rc=", (uint32_t)rc);
    log_line_hex("nvt id[0..3]=", (uint32_t)g_nvt.id[0] | ((uint32_t)g_nvt.id[1] << 8) | ((uint32_t)g_nvt.id[2] << 16) | ((uint32_t)g_nvt.id[3] << 24));
    if (rc) return rc;

    volatile uint32_t *lcd_id = map_mmio(PAGANI_TLMM_GPIO(PAGANI_TOUCH_LCD_ID), 0x1000);
    int boe = 0;
    if (lcd_id) {
        boe = (mmio_rd((void *)lcd_id, 4) & 1) != 0;
        MmUnmapIoSpace((void *)lcd_id, 0x1000);
    }
    g_state.panel = (uint32_t)boe;
    log_line_hex("panel boe=", (uint32_t)boe);

    rc = boe ? nvt_fw_parse(&g_nvt_fw, nvt_fw_boe, nvt_fw_boe_len)
             : nvt_fw_parse(&g_nvt_fw, nvt_fw_csot, nvt_fw_csot_len);
    log_line_hex("nvt_fw_parse rc=", (uint32_t)rc);
    if (rc) return rc;

    rc = nvt_download_firmware(&g_nvt, &g_nvt_fw);
    log_line_hex("nvt_download rc=", (uint32_t)rc);
    if (rc) return rc;

    rc = nvt_start_scanning(&g_nvt, &g_nvt_info);
    log_line_hex("nvt_start_scanning rc=", (uint32_t)rc);
    if (rc == NVT_ERR_BUS) return rc;

    nvt_touch_reset(&g_nvt_core);
    log_str("PianoTouch: ready!\r\n");
    return 0;
}

static void poll_once(void) {
    uint8_t hdr[NVT_THP_PEEK_LEN];
    int rc = nvt_peek_frame_header(&g_nvt, hdr);
    if (rc || !nvt_peek_valid(hdr)) return;
    unsigned counter = nvt_peek_counter(hdr);
    if (counter == g_nvt_counter) return;

    rc = nvt_read_frame(&g_nvt, g_nvt_frame);
    if (rc || !nvt_frame_header_valid(g_nvt_frame)) return;
    g_nvt_counter = nvt_frame_counter(g_nvt_frame);

    unsigned type = nvt_frame_type(g_nvt_frame);
    if (type == 3) type = 4;
    nvt_frame_matrix(g_nvt_frame, g_nvt_matrix);

    struct nvt_contact contacts[PIANO_MAX_CONTACTS];
    int n = nvt_touch_process(&g_nvt_core, g_nvt_matrix, type, contacts, PIANO_MAX_CONTACTS);
    if (n < 0) return;

    KIRQL irql = KeAcquireSpinLockRaiseToDpc(&g_lock);
    g_state.frames++;
    if (n > 0 || g_state.count > 0) {
        g_state.seq++;
    }
    g_state.count = (uint32_t)n;
    k_memset(g_state.contacts, 0, sizeof(g_state.contacts));
    for (int i = 0; i < n && i < PIANO_MAX_CONTACTS; ++i) {
        unsigned slot = (unsigned)contacts[i].slot % PIANO_MAX_CONTACTS;
        uint32_t px = (uint32_t)contacts[i].x * 3200u / NVT_LONG_AXIS_MAX;
        uint32_t py = 2136u - (uint32_t)contacts[i].y * 2136u / NVT_SHORT_AXIS_MAX;
        if (px > 3199) px = 3199;
        if (py > 2135) py = 2135;
        g_state.contacts[i].x = (uint16_t)px;
        g_state.contacts[i].y = (uint16_t)py;
        g_state.contacts[i].slot = (uint8_t)slot;
        g_state.contacts[i].active = 1;
    }
    KeReleaseSpinLock(&g_lock, irql);
}

static void TouchWorkerThread(PVOID ctx) {
    (void)ctx;
    delay_ms(10000);
    log_str("Worker awake\r\n");
    flush_log_to_disk();
    int rc = touch_init();
    g_state.init_rc = rc;
    flush_log_to_disk();

    while (!g_stop) {
        if (rc == 0) poll_once();
        delay_ms(4);
    }
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static NTSTATUS DispatchCreateClose(PDEVICE_OBJECT DevObj, PIRP Irp) {
    (void)DevObj;
    *(NTSTATUS *)((uint8_t *)Irp + IRP_STATUS_OFF) = STATUS_SUCCESS;
    *(ULONG_PTR *)((uint8_t *)Irp + IRP_INFO_OFF) = 0;
    IofCompleteRequest(Irp, 0);
    return STATUS_SUCCESS;
}

static NTSTATUS DispatchRead(PDEVICE_OBJECT DevObj, PIRP Irp) {
    (void)DevObj;
    uint8_t *stack = *(uint8_t **)((uint8_t *)Irp + IRP_CURSTACK_OFF);
    ULONG len = *(ULONG *)(stack + STACK_READ_LEN_OFF);
    PVOID sysbuf = *(PVOID *)((uint8_t *)Irp + IRP_SYSBUF_OFF);

    if (!sysbuf || len < sizeof(PIANO_TOUCH_STATE)) {
        *(NTSTATUS *)((uint8_t *)Irp + IRP_STATUS_OFF) = STATUS_BUFFER_TOO_SMALL;
        *(ULONG_PTR *)((uint8_t *)Irp + IRP_INFO_OFF) = 0;
        IofCompleteRequest(Irp, 0);
        return STATUS_BUFFER_TOO_SMALL;
    }

    KIRQL irql = KeAcquireSpinLockRaiseToDpc(&g_lock);
    k_memcpy(sysbuf, &g_state, sizeof(PIANO_TOUCH_STATE));
    KeReleaseSpinLock(&g_lock, irql);

    *(NTSTATUS *)((uint8_t *)Irp + IRP_STATUS_OFF) = STATUS_SUCCESS;
    *(ULONG_PTR *)((uint8_t *)Irp + IRP_INFO_OFF) = sizeof(PIANO_TOUCH_STATE);
    IofCompleteRequest(Irp, 0);
    return STATUS_SUCCESS;
}

static void DriverUnload(PDRIVER_OBJECT DriverObject) {
    UNICODE_STRING sym;
    g_stop = 1;
    delay_ms(20);
    RtlInitUnicodeString(&sym, L"\\DosDevices\\PianoTouch");
    IoDeleteSymbolicLink(&sym);
    if (g_devObj) IoDeleteDevice(g_devObj);
    (void)DriverObject;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    (void)RegistryPath;
    UNICODE_STRING devName, symName;
    KeInitializeSpinLock(&g_lock);
    k_memset(&g_state, 0, sizeof(g_state));
    g_state.magic = PIANO_TOUCH_MAGIC;
    g_state.init_rc = 1;

    RtlInitUnicodeString(&devName, L"\\Device\\PianoTouch");
    RtlInitUnicodeString(&symName, L"\\DosDevices\\PianoTouch");

    NTSTATUS st = IoCreateDevice(DriverObject, 0, &devName, FILE_DEVICE_UNKNOWN, 0, 0, &g_devObj);
    if (st != STATUS_SUCCESS) return st;

    *(ULONG *)((uint8_t *)g_devObj + DEVICE_OBJ_FLAGS_OFF) |= DO_BUFFERED_IO;
    *(ULONG *)((uint8_t *)g_devObj + DEVICE_OBJ_FLAGS_OFF) &= ~DO_DEVICE_INITIALIZING;

    IoCreateSymbolicLink(&symName, &devName);

    PDRIVER_DISPATCH *maj = (PDRIVER_DISPATCH *)((uint8_t *)DriverObject + DRIVER_OBJ_MAJOR_OFF);
    maj[IRP_MJ_CREATE] = DispatchCreateClose;
    maj[IRP_MJ_CLOSE]  = DispatchCreateClose;
    maj[IRP_MJ_READ]   = DispatchRead;
    *(PDRIVER_UNLOAD *)((uint8_t *)DriverObject + DRIVER_OBJ_UNLOAD_OFF) = DriverUnload;

    HANDLE hThread = NULL;
    st = PsCreateSystemThread(&hThread, 0x001FFFFF, NULL, NULL, NULL, TouchWorkerThread, NULL);
    if (st == STATUS_SUCCESS && hThread) ZwClose(hThread);

    return STATUS_SUCCESS;
}
