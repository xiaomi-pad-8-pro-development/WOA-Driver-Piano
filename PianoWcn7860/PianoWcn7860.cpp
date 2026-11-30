extern "C" {
#include "../touch_drv/win_kcompat.h"
#include "Sm8750Rpmh.h"
#include "Sm8750AossQmp.h"
#include "WifiPmic.h"
#include "WifiDma.h"
#include "nw_abi.h"
#include "PianoWcnIoctl.h"
__declspec(dllimport) NTSTATUS __stdcall ZwFlushBuffersFile(HANDLE FileHandle, PIO_STATUS_BLOCK IoStatusBlock);
extern "C" int nw_board_option(const char *name, int fallback) {
    if (name && name[0] == 'c' && name[1] == 'b' && name[2] == 'c' && name[3] == '\0') return 0;
    if (name && name[0] == 'q' && name[1] == 'd' && name[2] == 's' && name[3] == 's' && name[4] == '\0') return 1;
    return fallback;
}
extern "C" void nw_log_smmu_fault(void);
void *memset(void *dst, int c, size_t n) { return k_memset(dst, c, n); }
void *memcpy(void *dst, const void *src, size_t n) { return k_memcpy(dst, src, n); }
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
    for (size_t i = 0; i < n; ++i) if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    return 0;
}
}
#include "WifiBringup.h"
#include "WifiUtil.h"
#include "ScmiPerf.h"

using namespace pagani_wifi;

static volatile int g_wifi_ready = 0;

/* Log buffer (64 KiB) */
static char g_log[65536];
static size_t g_log_pos = 0;

static void append_str(const char *s) {
    while (*s && g_log_pos + 1 < sizeof(g_log)) {
        g_log[g_log_pos++] = *s++;
    }
    g_log[g_log_pos] = '\0';
}

static void append_line(const char *s) {
    append_str(s);
    append_str("\r\n");
}

static NTSTATUS flush_log(void) {
    UNICODE_STRING path;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    HANDLE hFile = NULL;
    RtlInitUnicodeString(&path, (PCWSTR)L"\\??\\C:\\PianoWcn7860.log");
    k_memset(&oa, 0, sizeof(oa));
    oa.Length = sizeof(oa);
    oa.ObjectName = &path;
    oa.Attributes = OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE;
    NTSTATUS st = ZwCreateFile(&hFile, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL,
                               0x80, FILE_SHARE_READ | 0x2, 0x00000003 /* FILE_OPEN_IF */,
                               FILE_SYNCHRONOUS_IO_NONALERT | 0x00000002 /* FILE_WRITE_THROUGH */, NULL, 0);
    if (st == STATUS_SUCCESS && hFile) {
        LARGE_INTEGER off0;
        off0.QuadPart = 0;
        ZwWriteFile(hFile, NULL, NULL, NULL, &iosb, g_log, (ULONG)sizeof(g_log), &off0, NULL);
        ZwFlushBuffersFile(hFile, &iosb);
        ZwClose(hFile);
    }
    return st;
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

/* MMIO windows */
struct WinMap {
    volatile uint32_t *va;
    uint64_t phys;
    uint32_t size;
};

static WinMap g_wins[kWinCount];
static WinMap g_cmd_db_win, g_rsc_win, g_spmi_core, g_spmi_cnfg, g_spmi_obs, g_spmi_chan, g_aoss, g_ipcc;
static unsigned g_spmi_chan_apid = 0xffffffffu;
static Sm8750CmdDb *g_db = NULL;
static int g_db_state = 1;
static Sm8750AossQmp g_qmp;
static bool g_qmp_ready = false;

static bool map_win(WinMap &w, uint64_t phys, uint32_t size) {
    if (w.va) return true;
    PHYSICAL_ADDRESS pa;
    pa.QuadPart = (LONGLONG)phys;
    w.va = (volatile uint32_t *)MmMapIoSpace(pa, size, 0 /* MmNonCached */);
    w.phys = phys;
    w.size = size;
    return w.va != NULL;
}

static uint32_t win_rd(const WinMap &w, uint32_t off) {
    if (!w.va || off + 4 > w.size) return 0xffffffffu;
    uint32_t v = w.va[off / 4];
    __asm__ volatile("dsb sy" ::: "memory");
    return v;
}

static void win_wr(const WinMap &w, uint32_t off, uint32_t val) {
    if (!w.va || off + 4 > w.size) return;
    w.va[off / 4] = val;
    __asm__ volatile("dsb sy" ::: "memory");
}

/* Hw callbacks */
static uint32_t hw_read(void *, unsigned win, uint32_t off) {
    if (win >= kWinCount) return 0xffffffffu;
    return win_rd(g_wins[win], off);
}

static void hw_write(void *, unsigned win, uint32_t off, uint32_t val) {
    if (win >= kWinCount) return;
    win_wr(g_wins[win], off, val);
}

static void hw_udelay(void *, unsigned us) { delay_us_busy(us); }
static void hw_msleep(void *, unsigned ms) { delay_ms(ms); }

static uint64_t hw_now_ms(void *) {
    LARGE_INTEGER freq, t;
    t = KeQueryPerformanceCounter(&freq);
    if (freq.QuadPart <= 0) freq.QuadPart = 19200000LL;
    return (uint64_t)(t.QuadPart * 1000LL / freq.QuadPart);
}

static int hw_vote_lock(void *, int take) {
    (void)take;
    return 0;
}

static uint32_t io_rd(void *ctx, uint32_t off) { return win_rd(*static_cast<WinMap *>(ctx), off); }
static void io_wr(void *ctx, uint32_t off, uint32_t val) { win_wr(*static_cast<WinMap *>(ctx), off, val); }
static void io_delay(void *, unsigned us) { delay_us_busy(us); }

static const Sm8750RpmhIo kDrv2 = {&g_rsc_win, io_rd, io_wr, io_delay};
static const Sm8750RpmhIo kCmdDbIo = {&g_cmd_db_win, io_rd, io_wr, io_delay};
static const Sm8750AossQmpIo kQmpRam = {&g_aoss, io_rd, io_wr, io_delay};
static const Sm8750AossQmpIo kQmpIpcc = {&g_ipcc, io_rd, io_wr, io_delay};

static int ensure_cmd_db(void) {
    if (g_db_state <= 0) return g_db_state;
    g_db = (Sm8750CmdDb *)ExAllocatePoolWithTag(0, sizeof(Sm8750CmdDb), 'nWcP');
    if (!g_db) return g_db_state = -12;
    k_memset(g_db, 0, sizeof(Sm8750CmdDb));
    if (!map_win(g_cmd_db_win, kCmdDb, kCmdDbBytes) || !map_win(g_rsc_win, kRscDrv2, 0x10000))
        return g_db_state = -14;
    g_db_state = Sm8750CmdDbCopy(&kCmdDbIo, g_db);
    char line[128]; PwText t; pw_text_start(&t, line, sizeof(line));
    pw_text_str(&t, "[wifi] cmd-db"); pw_text_kd(&t, "rc", g_db_state);
    pw_text_kx(&t, "drv2", win_rd(g_rsc_win, 0));
    append_line(line);
    return g_db_state;
}

static int rpmh_send(uint32_t addr, uint32_t data, const char *what) {
    Sm8750RpmhCmd cmd = {addr, data};
    Sm8750RpmhResult res;
    k_memset(&res, 0, sizeof(res));
    int rc = Sm8750RpmhWriteActive(&kDrv2, &cmd, 1, 1, &res);
    if (rc) {
        char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] rpmh "); pw_text_str(&t, what);
        pw_text_kx(&t, "addr", addr); pw_text_kx(&t, "data", data);
        pw_text_kd(&t, "rc", rc); pw_text_kd(&t, "step", res.step);
        append_line(line);
    }
    return rc;
}

static int hw_vrm(void *, const char *resource, uint32_t reg, uint32_t value, uint32_t *address) {
    int rc = ensure_cmd_db();
    if (rc) return rc;
    uint32_t base = 0;
    if ((rc = Sm8750CmdDbVrm(g_db, resource, &base))) return rc;
    if (address) *address = base;
    return rpmh_send(base + reg, value, resource);
}

static int hw_bcm(void *, const char *name, uint32_t avg, uint32_t peak, uint32_t buswidth, uint32_t *vote) {
    int rc = ensure_cmd_db();
    if (rc) return rc;
    uint32_t addr = 0, unit = 0;
    uint16_t width = 0;
    uint8_t vcd = 0;
    if ((rc = Sm8750CmdDbBcm(g_db, name, &addr, &unit, &width, &vcd))) return rc;
    uint32_t data = Sm8750BcmCommand(1, 1, bcmVote(avg, width, buswidth, unit), bcmVote(peak, width, buswidth, unit));
    if (vote) *vote = data;
    return rpmh_send(addr, data, name);
}

/* SPMI */
static uint32_t spmi_core(void *, uint32_t off) { return win_rd(g_spmi_core, off); }
static uint32_t spmi_cnfg(void *, uint32_t off) { return win_rd(g_spmi_cnfg, off); }
static uint32_t spmi_obs_rd(void *, uint32_t off) { return win_rd(g_spmi_obs, off); }
static void spmi_obs_wr(void *, uint32_t off, uint32_t val) { win_wr(g_spmi_obs, off, val); }

static bool spmi_chan(unsigned apid) {
    if (g_spmi_chan_apid == apid && g_spmi_chan.va) return true;
    if (g_spmi_chan.va) { MmUnmapIoSpace((void *)g_spmi_chan.va, g_spmi_chan.size); g_spmi_chan.va = NULL; }
    g_spmi_chan_apid = apid;
    return map_win(g_spmi_chan, PW_SPMI_CHAN + (uint64_t)apid * PW_SPMI_CHAN_STRIDE, PW_SPMI_CHAN_STRIDE);
}

static uint32_t spmi_chan_rd(void *, unsigned apid, uint32_t off) {
    return spmi_chan(apid) ? win_rd(g_spmi_chan, off) : 0xffffffffu;
}
static void spmi_chan_wr(void *, unsigned apid, uint32_t off, uint32_t val) {
    if (spmi_chan(apid)) win_wr(g_spmi_chan, off, val);
}
static void spmi_delay(void *, unsigned us) { delay_us_busy(us); }

static const PwSpmiIo kSpmi = {NULL, spmi_core, spmi_cnfg, spmi_obs_rd, spmi_obs_wr, spmi_chan_rd, spmi_chan_wr, spmi_delay};

static bool spmi_mapped(void) {
    return map_win(g_spmi_core, PW_SPMI_CORE, PW_SPMI_CORE_BYTES) &&
           map_win(g_spmi_cnfg, PW_SPMI_CNFG, PW_SPMI_CNFG_BYTES) &&
           map_win(g_spmi_obs, PW_SPMI_OBS, PW_SPMI_OBS_BYTES);
}

static int hw_pmic(void *, uint16_t ppid, uint8_t *status, uint8_t *enable, uint8_t *mode, uint16_t *mv) {
    if (!spmi_mapped()) return -14;
    return pw_pmic_rail(&kSpmi, ppid, status, enable, mode, mv);
}

static int hw_sleep_clock(void *, int write) {
    if (!spmi_mapped()) return -14;
    PwSleepClock s;
    int rc = pw_pmic_sleep_clock(&kSpmi, write, &s);
    char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
    pw_text_str(&t, "[wifi] pmk8550 gpio3");
    pw_text_kd(&t, "apid", s.apid); pw_text_kd(&t, "owner", s.owner);
    pw_text_kx(&t, "mode", s.regs[2]); pw_text_kx(&t, "en", s.regs[8]);
    pw_text_kd(&t, "written", s.written); pw_text_kd(&t, "rc", rc);
    append_line(line);
    return rc;
}

static int hw_pdc(void *, const char *msg) {
    if (!g_qmp_ready) {
        if (!map_win(g_aoss, 0xc300000, 0x400) || !map_win(g_ipcc, 0x406000, 0x1000)) return -14;
        Sm8750AossQmpInit(&g_qmp, &kQmpRam, Sm8750AossQmpMsgramBytes, &kQmpIpcc);
        g_qmp_ready = true;
    }
    int rc = Sm8750AossQmpSend(&g_qmp, msg);
    char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
    pw_text_str(&t, "[wifi] qmp "); pw_text_str(&t, msg); pw_text_kd(&t, "rc", rc);
    append_line(line);
    return rc;
}

static void hw_log(void *, const char *s) { append_line(s); }

/* SMMU v2 bypass takeover for WCN7860 SID 0x1401 / 0x1400 */
static WinMap g_smmu;
static unsigned smmu_addr_bits(unsigned code) {
    switch (code) {
        case 0: return 32; case 1: return 36; case 2: return 40;
        case 3: return 42; case 4: return 44; case 5: return 48;
        default: return 0;
    }
}
static int smmu_takeover(uint16_t stream, uint64_t dma, uint64_t bytes) {
    if (!map_win(g_smmu, kAppsSmmu, kAppsSmmuBytes)) return -12;
    uint32_t idr0 = win_rd(g_smmu, 0x20), idr1 = win_rd(g_smmu, 0x24), idr2 = win_rd(g_smmu, 0x28);
    unsigned count = idr0 & 255, banks = idr1 & 255, pages = 1U << (((idr1 >> 28) & 7) + 1);
    if (!(idr0 & (1U << 30)) || !(idr2 & (1U << 12))) return -1;
    for (unsigned s = 0; s <= 8; s += 4) {
        unsigned bits = smmu_addr_bits((idr2 >> s) & 15);
        if (!bits || !bytes || dma >= (1ULL << bits) || bytes > (1ULL << bits) - dma) return -2;
    }
    if ((idr1 >> 31) || !count || pages > 128 || banks < 2 || banks > 128 ||
        (pages + banks) * 4096 > kAppsSmmuBytes) return -3;
    if (count > 128) count = 128;

    unsigned chosen_slot = 0xffffffffu, chosen_bank = 0;
    int reuse = 0;
    for (unsigned attempt = 0; attempt < 8 && attempt + 1 < banks; ++attempt) {
        unsigned bank = banks - 1 - attempt, slot = 0xffffffffu, matches = 0;
        int ok = 1, local_reuse = 0;
        for (unsigned i = 0; i < count; ++i) {
            uint32_t smr = win_rd(g_smmu, 0x800 + 4 * i);
            if (!(smr & 0x80000000U)) { if (!matches && slot == 0xffffffffu) slot = i; continue; }
            uint32_t s2cr = win_rd(g_smmu, 0xc00 + 4 * i);
            uint32_t mask = (smr >> 16) & 0x7fff;
            int match = (((smr ^ stream) & 0xffff & ~mask) == 0);
            int our_bank = (((s2cr >> 16) & 3) == 0) && ((s2cr & 255) == bank);
            if (match) {
                ++matches;
                if (matches > 1 || mask || !our_bank) { ok = 0; break; }
                local_reuse = 1; slot = i;
            } else if (our_bank) { ok = 0; break; }
        }
        if (!ok || slot == 0xffffffffu) continue;
        uint32_t sctlr = win_rd(g_smmu, (pages + bank) * 4096);
        if ((sctlr & 1) || (local_reuse && (sctlr || win_rd(g_smmu, 0x1000 + 4 * bank) != 0x10000 ||
            (win_rd(g_smmu, 0x1800 + 4 * bank) & ~1U)))) continue;
        chosen_slot = slot; chosen_bank = bank; reuse = local_reuse; break;
    }
    if (chosen_slot == 0xffffffffu) return -4;

    unsigned cb = (pages + chosen_bank) * 4096;
    if (!reuse) win_wr(g_smmu, cb, 0);
    if (win_rd(g_smmu, cb) != 0) return -5;
    if (win_rd(g_smmu, 0x1800 + 4 * chosen_bank) != 1) win_wr(g_smmu, 0x1800 + 4 * chosen_bank, 1);
    if (!reuse) win_wr(g_smmu, 0x1000 + 4 * chosen_bank, 0x10000);
    if (win_rd(g_smmu, 0x1800 + 4 * chosen_bank) != 1 ||
        win_rd(g_smmu, 0x1000 + 4 * chosen_bank) != 0x10000 ||
        win_rd(g_smmu, cb) != 0) return -6;
    if (!reuse) {
        win_wr(g_smmu, 0xc00 + 4 * chosen_slot, chosen_bank);
        if (win_rd(g_smmu, 0xc00 + 4 * chosen_slot) != chosen_bank) return -7;
        win_wr(g_smmu, 0x800 + 4 * chosen_slot, 0x80000000U | stream);
    }
    if (win_rd(g_smmu, 0x800 + 4 * chosen_slot) != (0x80000000U | stream) ||
        win_rd(g_smmu, 0xc00 + 4 * chosen_slot) != chosen_bank) return -8;

    win_wr(g_smmu, 0x68, 0xffffffffU);
    win_wr(g_smmu, 0x70, 0xffffffffU);
    for (unsigned n = 0; n < 10000; ++n) {
        if (!(win_rd(g_smmu, 0x74) & 1)) return 0;
        delay_us_busy(10);
    }
    return -9;
}

/* MHI BAR0 + DMA cache callbacks */
static WinMap g_bar0;
extern "C" void nw_log_smmu_fault(void) {
    char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
    pw_text_str(&t, "[wifi] rddm_smmu");
    if (g_smmu.va) {
        pw_text_kx(&t, "gfsr", win_rd(g_smmu, 0x48));
        pw_text_kx(&t, "gfar", ((uint64_t)win_rd(g_smmu, 0x50) << 32) | win_rd(g_smmu, 0x4c));
        pw_text_kx(&t, "syn0", win_rd(g_smmu, 0x54));
        pw_text_kx(&t, "syn1", win_rd(g_smmu, 0x58));
    }
    append_line(line);
    flush_log();
}
static uint32_t mhi_rd(void *, uint32_t reg) { return win_rd(g_bar0, reg); }
static void mhi_wr(void *, uint32_t reg, uint32_t val) { win_wr(g_bar0, reg, val); }
static void mhi_clean(void *, const void *va, size_t bytes) {
    uint64_t ctr; __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    uintptr_t line = 4ULL << ((ctr >> 16) & 15), end = (uintptr_t)va + bytes;
    for (uintptr_t at = (uintptr_t)va & ~(line - 1); at < end; at += line)
        __asm__ volatile("dc civac, %0" :: "r"(at) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}

static uint8_t *load_file(PCWSTR path_str, uint32_t *out_size, uint32_t max_bytes) {
    UNICODE_STRING path; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK iosb; HANDLE hFile = NULL;
    RtlInitUnicodeString(&path, path_str);
    k_memset(&oa, 0, sizeof(oa));
    oa.Length = sizeof(oa); oa.ObjectName = &path;
    oa.Attributes = OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE;
    NTSTATUS st = ZwCreateFile(&hFile, GENERIC_READ | SYNCHRONIZE, &oa, &iosb, NULL,
                               0x80, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (st != STATUS_SUCCESS || !hFile) return NULL;
    uint8_t *buf = (uint8_t *)ExAllocatePoolWithTag(0, max_bytes, 'wFcP');
    if (!buf) { ZwClose(hFile); return NULL; }
    uint32_t total = 0;
    while (total < max_bytes) {
        k_memset(&iosb, 0, sizeof(iosb));
        st = ZwReadFile(hFile, NULL, NULL, NULL, &iosb, buf + total, max_bytes - total, NULL, NULL);
        if (st != STATUS_SUCCESS || iosb.Information == 0) break;
        total += (uint32_t)iosb.Information;
    }
    ZwClose(hFile);
    *out_size = total;
    return buf;
}

static const Hw kHw = {
    NULL, hw_read, hw_write, hw_udelay, hw_msleep, hw_now_ms,
    hw_vote_lock, hw_vrm, hw_bcm, hw_pmic, hw_sleep_clock, hw_pdc, hw_log, NULL
};

static WinMap g_scmi_tx, g_scmi_shm;
static uint32_t scmi_rd(void *, uint32_t off) { return win_rd(g_scmi_shm, off); }
static void scmi_wr(void *, uint32_t off, uint32_t v) { win_wr(g_scmi_shm, off, v); }
static void scmi_ring(void *, uint32_t v) { win_wr(g_scmi_tx, scmi::kDoorbell, v); }
static uint64_t scmi_now(void *) {
    uint64_t v; __asm__ volatile("isb\n\tmrs %0, cntvct_el0" : "=r"(v) :: "memory"); return v;
}
static void scmi_pause(void *, uint64_t w) { if (w < 1920) __asm__ volatile("yield" ::: "memory"); else delay_ms(1); }
static bool scmi_allowed(void *) { return true; }

static void boost_cpu_scmi(void) {
    if (!map_win(g_scmi_tx, scmi::kTxBase, scmi::kTxBytes) ||
        !map_win(g_scmi_shm, scmi::kShmemBase, scmi::kShmemBytes)) {
        append_line("[cpu] scmi map failed");
        return;
    }
    scmi::Perf *p = (scmi::Perf *)ExAllocatePoolWithTag(0, sizeof(scmi::Perf), 'cScP');
    if (!p) return;
    k_memset(p, 0, sizeof(scmi::Perf));
    p->channel.io = {NULL, scmi_rd, scmi_wr, scmi_ring, scmi_now, scmi_pause, scmi_allowed, 19200000ULL, 30};
    scmi::Result r = scmi::probe(p);
    scmi::Result r0 = {}, r1 = {};
    if (scmi::ok(r)) {
        if (p->domain[0].count > 0) r0 = scmi::levelSet(p, 0, p->domain[0].count - 1);
        if (p->domain[1].count > 0) r1 = scmi::levelSet(p, 1, p->domain[1].count - 1);
    }
    char line[192]; PwText t; pw_text_start(&t, line, sizeof(line));
    pw_text_str(&t, "[cpu] scmi");
    pw_text_kd(&t, "probe", (int)r.error);
    pw_text_kd(&t, "d0_cnt", p->domain[0].count);
    pw_text_kd(&t, "d0_rc", (int)r0.error);
    pw_text_kd(&t, "d1_cnt", p->domain[1].count);
    pw_text_kd(&t, "d1_rc", (int)r1.error);
    append_line(line);
    ExFreePoolWithTag(p, 'cScP');
}

static void WcnWorkerThread(PVOID ctx) {
    (void)ctx;
    delay_ms(6000);
    append_line("PianoWcn7860: worker awake");
    for (int w = 0; w < 60; ++w) {
        if (flush_log() == STATUS_SUCCESS) break;
        delay_ms(500);
    }
    boost_cpu_scmi();
    flush_log();

    for (unsigned i = 0; i < kWinCount; ++i) {
        if (!map_win(g_wins[i], kWinBase[i], kWinBytes[i])) {
            char line[96]; PwText t; pw_text_start(&t, line, sizeof(line));
            pw_text_str(&t, "[wifi] map_win failed win="); pw_text_udec(&t, i);
            append_line(line);
            flush_log();
            PsTerminateSystemThread(STATUS_SUCCESS);
            return;
        }
    }

    Bringup b;
    b.hw = &kHw;
    b.opt.stage = 4;
    b.opt.maxGen = 2;
    b.opt.pdc = 1;
    b.opt.sleepClock = 1;
    b.opt.s7iVote = 1;

    int rc = survey(b);
    {
        char line[128]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] survey"); pw_text_kd(&t, "rc", rc); pw_text_kd(&t, "step", b.step);
        append_line(line);
        flush_log();
    }

    rc = powerOn(b);
    {
        char line[128]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] powerOn"); pw_text_kd(&t, "rc", rc); pw_text_kd(&t, "step", b.step);
        append_line(line);
        flush_log();
    }
    if (rc) { PsTerminateSystemThread(STATUS_SUCCESS); return; }

    /* Also vote GEM_NOC SH1 & EBI MC0 for PCIe -> DDR DMA path */
    {
        uint32_t bv1 = 0, bv2 = 0;
        int r1 = hw_bcm(NULL, "SH1", kBusBw[4].avg1, kBusBw[4].peak1, 16, &bv1);
        int r2 = hw_bcm(NULL, "MC0", kBusBw[4].avg1, kBusBw[4].peak1, 4, &bv2);
        char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] path bcm");
        pw_text_kd(&t, "sh1_rc", r1); pw_text_kx(&t, "sh1", bv1);
        pw_text_kd(&t, "mc0_rc", r2); pw_text_kx(&t, "mc0", bv2);
        append_line(line);
        flush_log();
    }

    rc = linkUp(b);
    {
        char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] linkUp"); pw_text_kd(&t, "rc", rc); pw_text_kd(&t, "step", b.step);
        pw_text_kx(&t, "epId", b.endpointId); pw_text_kx(&t, "link", b.linkStatus);
        pw_text_kd(&t, "ms", b.linkMs);
        append_line(line);
        flush_log();
    }
    if (rc) { PsTerminateSystemThread(STATUS_SUCCESS); return; }

    /* Also vote GEM_NOC SH1 & EBI MC0 for PCIe -> DDR DMA path */
    {
        uint32_t bv1 = 0, bv2 = 0;
        int r1 = hw_bcm(NULL, "SH1", kBusBw[4].avg1, kBusBw[4].peak1, 16, &bv1);
        int r2 = hw_bcm(NULL, "MC0", kBusBw[4].avg1, kBusBw[4].peak1, 4, &bv2);
        char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] path bcm");
        pw_text_kd(&t, "sh1_rc", r1); pw_text_kx(&t, "sh1", bv1);
        pw_text_kd(&t, "mc0_rc", r2); pw_text_kx(&t, "mc0", bv2);
        append_line(line);
        flush_log();
    }

    rc = endpoint(b);
    {
        char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] endpoint"); pw_text_kd(&t, "rc", rc); pw_text_kd(&t, "step", b.step);
        pw_text_kx(&t, "bar", b.barAddress); pw_text_kx(&t, "bytes", b.barBytes);
        pw_text_kx(&t, "cmd", b.command);
        append_line(line);
        flush_log();
    }
    if (rc) { PsTerminateSystemThread(STATUS_SUCCESS); return; }

    /* Also vote GEM_NOC SH1 & EBI MC0 for PCIe -> DDR DMA path */
    {
        uint32_t bv1 = 0, bv2 = 0;
        int r1 = hw_bcm(NULL, "SH1", kBusBw[4].avg1, kBusBw[4].peak1, 16, &bv1);
        int r2 = hw_bcm(NULL, "MC0", kBusBw[4].avg1, kBusBw[4].peak1, 4, &bv2);
        char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] path bcm");
        pw_text_kd(&t, "sh1_rc", r1); pw_text_kx(&t, "sh1", bv1);
        pw_text_kd(&t, "mc0_rc", r2); pw_text_kx(&t, "mc0", bv2);
        append_line(line);
        flush_log();
    }

    /* Stage 6: Ath12kWifi full stack (MHI + QMI + WMI + mac80211 + scan) */
    uint32_t dma_bytes = 64u * 1024u * 1024u;
    PHYSICAL_ADDRESS lo, hi32, hi36, bd;
    lo.QuadPart = 0; hi32.QuadPart = 0xFFFFFFFFLL; hi36.QuadPart = 0xFFFFFFFFFLL; bd.QuadPart = 0;
    uint8_t *dma_va = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(dma_bytes, lo, hi32, bd, 0 /* MmNonCached */);
    if (!dma_va) { dma_bytes = 32u * 1024u * 1024u; dma_va = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(dma_bytes, lo, hi32, bd, 0); }
    if (!dma_va) { dma_bytes = 16u * 1024u * 1024u; dma_va = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(dma_bytes, lo, hi32, bd, 0); }
    if (!dma_va) dma_va = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(dma_bytes, lo, hi36, bd, 0);
    uint64_t dma_bus = dma_va ? (uint64_t)MmGetPhysicalAddress(dma_va).QuadPart : 0;
    {
        char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] dma_alloc"); pw_text_kx(&t, "va", (uint64_t)dma_va);
        pw_text_kx(&t, "bus", dma_bus); pw_text_kx(&t, "bytes", dma_bytes);
        append_line(line);
        flush_log();
    }
    if (!dma_va || !dma_bus) { PsTerminateSystemThread(STATUS_SUCCESS); return; }

    int smmu_rc = smmu_takeover(kSidEndpoint, dma_bus, dma_bytes);
    int smmu_rp = smmu_takeover(kSidRootPort, dma_bus, dma_bytes);
    {
        char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] smmu"); pw_text_kx(&t, "sid", kSidEndpoint); pw_text_kd(&t, "rc", smmu_rc);
        pw_text_kx(&t, "rp", kSidRootPort); pw_text_kd(&t, "rp_rc", smmu_rp);
        append_line(line);
        flush_log();
    }
    if (smmu_rc) { PsTerminateSystemThread(STATUS_SUCCESS); return; }

    if (!map_win(g_bar0, b.barAddress, (uint32_t)b.barBytes)) {
        append_line("[wifi] map bar0 failed");
        flush_log();
        PsTerminateSystemThread(STATUS_SUCCESS);
        return;
    }

    static PwDma *g_dma = NULL;
    g_dma = (PwDma *)ExAllocatePoolWithTag(0, sizeof(PwDma), 'dWcP');
    if (!g_dma) { append_line("[wifi] dma struct alloc failed"); flush_log(); PsTerminateSystemThread(STATUS_SUCCESS); return; }
    k_memset(g_dma, 0, sizeof(PwDma));
    pw_dma_init(g_dma, dma_va, dma_bus, dma_bytes);

    static uint8_t s_pcie_cap = 0, s_msi_cap = 0;
    {
        uint32_t ptr = win_rd(g_wins[kWinCfg], 0x34) & 0xffu;
        for (int iter = 0; iter < 32 && ptr >= 0x40 && ptr < 0x100; ++iter) {
            uint32_t hdr = win_rd(g_wins[kWinCfg], ptr);
            uint8_t id = (uint8_t)(hdr & 0xffu);
            if (id == 0x05 && !s_msi_cap) s_msi_cap = (uint8_t)ptr;
            if (id == 0x10 && !s_pcie_cap) s_pcie_cap = (uint8_t)ptr;
            ptr = (hdr >> 8) & 0xffu;
        }
    }
    static uint64_t s_dma_bus = dma_bus;
    win_wr(g_wins[kWinDbi], kMsiAddrLo, (uint32_t)dma_bus);
    win_wr(g_wins[kWinDbi], kMsiAddrHi, (uint32_t)(dma_bus >> 32));
    win_wr(g_wins[kWinDbi], kMsiIntrEnable, 0xffffffffu);
    win_wr(g_wins[kWinDbi], kMsiIntrMask, 0);
    if (s_pcie_cap) win_wr(g_wins[kWinCfg], s_pcie_cap + 0x10, win_rd(g_wins[kWinCfg], s_pcie_cap + 0x10) & ~3u);

    static const struct lx_platform plat = {
        []() -> uint64_t { return hw_now_ms(NULL); },
        [](unsigned int ms) { delay_ms(ms); },
        []() {},
        [](int lvl, const char *s) {
            if (lvl <= 7) { append_line(s); flush_log(); }
        },
        []() { flush_log(); for (;;) delay_ms(60000); },
        [](size_t n) -> void * {
            void *p = ExAllocatePoolWithTag(0, n ? n : 1, 'aWcP');
            if (p && n) k_memset(p, 0, n);
            return p;
        },
        [](void *p) { if (p) ExFreePoolWithTag(p, 'aWcP'); },
        [](size_t n, uint64_t *bus) -> void * { return pw_dma_alloc(g_dma, n, bus); },
        [](size_t, void *p, uint64_t) { pw_dma_free(g_dma, p); },
        [](void *p, size_t, int) -> uint64_t { return pw_dma_bus(g_dma, p); },
        [](uint64_t, size_t, int) { __asm__ volatile("dsb sy" ::: "memory"); },
        [](const char *path, const uint8_t **data, size_t *size) -> int {
            const char *base = path;
            for (const char *c = path; *c; ++c) if (*c == '/') base = c + 1;
            if (pw_streq(base, "wlan_mac.bin")) {
                static const char mac_txt[] = "address=025049414e4f\n";
                *data = (const uint8_t *)mac_txt; *size = sizeof(mac_txt) - 1; return 0;
            }
            PCWSTR fname = NULL;
            uint32_t max_sz = 512u * 1024u;
            if (pw_streq(base, "amss.bin")) { fname = (PCWSTR)L"\\??\\C:\\Windows\\System32\\drivers\\peach\\amss20.bin"; max_sz = 8u * 1024u * 1024u; }
            else if (pw_streq(base, "board.bin") || pw_streq(base, "board-2.bin")) { fname = (PCWSTR)L"\\??\\C:\\Windows\\System32\\drivers\\peach\\bdwlan.elf"; }
            else if (pw_streq(base, "regdb.bin")) { fname = (PCWSTR)L"\\??\\C:\\Windows\\System32\\drivers\\peach\\regdb_xiaomi.bin"; }
            else if (pw_streq(base, "m3.bin")) { fname = (PCWSTR)L"\\??\\C:\\Windows\\System32\\drivers\\peach\\phy_ucode20.elf"; }
            else if (pw_streq(base, "tmel_peach_20.elf")) { fname = (PCWSTR)L"\\??\\C:\\Windows\\System32\\drivers\\peach\\tmel_peach_20.elf"; max_sz = 2u * 1024u * 1024u; }
            else if (pw_streq(base, "aux_ucode.bin")) { fname = (PCWSTR)L"\\??\\C:\\Windows\\System32\\drivers\\peach\\aux_ucode20.elf"; }
            else if (pw_streq(base, "qdss_trace_config_v2.cfg")) { fname = (PCWSTR)L"\\??\\C:\\Windows\\System32\\drivers\\peach\\qdss_trace_config_v2.cfg"; }
            else return -1;
            uint32_t got = 0;
            uint8_t *buf = load_file(fname, &got, max_sz);
            if (!buf || !got) return -1;
            *data = buf; *size = got;
            return 0;
        }
    };

    static struct nw_board board;
    k_memset(&board, 0, sizeof(board));
    board.bar = (void *)g_bar0.va;
    board.bar_len = (size_t)b.barBytes;
    board.device_id = 0x110e;
    board.msi_cap = s_msi_cap;
    board.irq_base = 1000;
    board.cfg_read = [](int off, int size, uint32_t *v) -> int {
        uint32_t a = (off & 0x80000000) ? (uint32_t)s_pcie_cap + (uint32_t)(off & 0xff) : (uint32_t)off;
        uint32_t w = win_rd(g_wins[kWinCfg], a & ~3u);
        uint32_t sh = (a & 3u) * 8u;
        uint32_t mask = size == 1 ? 0xffu : size == 2 ? 0xffffu : 0xffffffffu;
        *v = (w >> sh) & mask;
        return 0;
    };
    board.cfg_write = [](int off, int size, uint32_t v) -> int {
        uint32_t a = (off & 0x80000000) ? (uint32_t)s_pcie_cap + (uint32_t)(off & 0xff) : (uint32_t)off;
        uint32_t sh = (a & 3u) * 8u;
        uint32_t mask = size == 1 ? 0xffu : size == 2 ? 0xffffu : 0xffffffffu;
        uint32_t w = (size == 4) ? v : ((win_rd(g_wins[kWinCfg], a & ~3u) & ~(mask << sh)) | ((v & mask) << sh));
        win_wr(g_wins[kWinCfg], a & ~3u, w);
        return 0;
    };
    board.msi_target = [](uint32_t *lo, uint32_t *hi, uint32_t *data) -> int {
        *lo = (uint32_t)s_dma_bus; *hi = (uint32_t)(s_dma_bus >> 32); *data = 0; return 0;
    };

    static volatile int s_scan_done = 0;
    static struct nw_wifi_events ev = {};
    ev.scan_done = []() { s_scan_done = 1; };
    nw_wifi_set_events(&ev);

    append_line("[wifi] pre-nw_wifi_start");
    flush_log();
    delay_ms(3000);

    int wr = nw_wifi_start(&plat, &board);
    {
        char line[128]; PwText t; pw_text_start(&t, line, sizeof(line));
        pw_text_str(&t, "[wifi] nw_wifi_start"); pw_text_kd(&t, "rc", wr);
        append_line(line);
        flush_log();
    }
    if (wr == 0) {
        g_wifi_ready = 1;
        int scan_sent = 0, scan_logged = 0;
        uint64_t next_flush = hw_now_ms(NULL) + 2000;
        for (;;) {
            int busy = nw_wifi_step();
            if (!scan_sent && nw_wifi_stats.stage >= 4) {
                scan_sent = 1;
                int sr = nw_wifi_scan(NULL, 0);
                char line[128]; PwText t; pw_text_start(&t, line, sizeof(line));
                pw_text_str(&t, "[wifi] stage4_scan"); pw_text_kd(&t, "rc", sr);
                append_line(line);
                flush_log();
            }
            if (s_scan_done && !scan_logged) {
                scan_logged = 1;
                int cnt = nw_wifi_bss_count();
                char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
                pw_text_str(&t, "[wifi] scan_done"); pw_text_kd(&t, "bss_count", cnt);
                append_line(line);
                for (int i = 0; i < cnt && i < 20; ++i) {
                    struct nw_bss_info bss;
                    if (nw_wifi_bss_get(i, &bss) == 0) {
                        char sline[160]; PwText ts; pw_text_start(&ts, sline, sizeof(sline));
                        pw_text_str(&ts, "[wifi] bss ");
                        pw_text_printable(&ts, (const char *)bss.ssid, bss.ssid_len);
                        pw_text_kd(&ts, "mhz", bss.freq_mhz);
                        pw_text_kd(&ts, "dbm", bss.signal_dbm);
                        append_line(sline);
                    }
                }
                flush_log();
            }
            uint64_t now = hw_now_ms(NULL);
            if (now >= next_flush) {
                next_flush = now + 2000;
                char line[160]; PwText t; pw_text_start(&t, line, sizeof(line));
                pw_text_str(&t, "[wifi] stat");
                pw_text_kd(&t, "stage", nw_wifi_stats.stage);
                pw_text_kd(&t, "scans", nw_wifi_stats.scans);
                pw_text_kd(&t, "bss", nw_wifi_stats.bss_seen);
                pw_text_kd(&t, "err", nw_wifi_stats.last_err);
                if (g_smmu.va) {
                    uint32_t gfsr = win_rd(g_smmu, 0x48);
                    if (gfsr) {
                        pw_text_kx(&t, "gfsr", gfsr);
                        pw_text_kx(&t, "gfar", ((uint64_t)win_rd(g_smmu, 0x50) << 32) | win_rd(g_smmu, 0x4c));
                        pw_text_kx(&t, "syn0", win_rd(g_smmu, 0x54));
                        pw_text_kx(&t, "syn1", win_rd(g_smmu, 0x58));
                    }
                }
                append_line(line);
                flush_log();
            }
            if (!busy) delay_ms(1);
        }
    }

    PsTerminateSystemThread(STATUS_SUCCESS);
}

static NTSTATUS WcnDispatchCreateClose(PDEVICE_OBJECT dev, PIRP irp) {
    (void)dev;
    *(NTSTATUS *)((uint8_t *)irp + IRP_STATUS_OFF) = STATUS_SUCCESS;
    *(ULONG_PTR *)((uint8_t *)irp + IRP_INFO_OFF) = 0;
    IofCompleteRequest(irp, 0);
    return STATUS_SUCCESS;
}

static NTSTATUS WcnDispatchIoctl(PDEVICE_OBJECT dev, PIRP irp) {
    (void)dev;
    uint8_t *stk = *(uint8_t **)((uint8_t *)irp + IRP_CURSTACK_OFF);
    ULONG out_len = *(ULONG *)(stk + 0x08);
    ULONG in_len  = *(ULONG *)(stk + 0x10);
    ULONG code    = *(ULONG *)(stk + 0x18);
    void *buf     = *(void **)((uint8_t *)irp + IRP_SYSBUF_OFF);

    NTSTATUS st = (NTSTATUS)0xC0000010L;
    ULONG_PTR info = 0;

    if (!g_wifi_ready) {
        st = (NTSTATUS)0xC00000A3L;
    } else if (code == PIANO_WCN_IOCTL(PIANO_WCN_METHOD_STATUS)) {
        if (out_len >= sizeof(PianoWcnStatus)) {
            struct nw_wifi_status nst = {};
            nw_wifi_status_get(&nst);
            PianoWcnStatus *out = (PianoWcnStatus *)buf;
            k_memset(out, 0, sizeof(*out));
            out->state = nst.state;
            out->result = nst.result;
            k_memcpy(out->bssid, nst.bssid, 6);
            out->ssid_len = nst.ssid_len;
            k_memcpy(out->ssid, nst.ssid, 32);
            out->freq_mhz = nst.freq_mhz;
            out->signal_dbm = nst.signal_dbm;
            k_memcpy(out->mac, nst.mac, 6);
            out->channels = nst.channels;
            out->stage = nw_wifi_stats.stage;
            out->scans = nw_wifi_stats.scans;
            out->frames = nw_wifi_stats.frames;
            out->beacons = nw_wifi_stats.beacons;
            out->bss_seen = nw_wifi_stats.bss_seen;
            out->last_err = nw_wifi_stats.last_err;
            st = STATUS_SUCCESS;
            info = sizeof(PianoWcnStatus);
        } else {
            st = STATUS_BUFFER_TOO_SMALL;
        }
    } else if (code == PIANO_WCN_IOCTL(PIANO_WCN_METHOD_SCAN)) {
        const uint8_t *ssid = NULL;
        size_t slen = 0;
        if (in_len >= sizeof(PianoWcnScanReq)) {
            const PianoWcnScanReq *req = (const PianoWcnScanReq *)buf;
            if (req->ssid_len > 0 && req->ssid_len <= 32) {
                ssid = req->ssid;
                slen = req->ssid_len;
            }
        }
        int rc = nw_wifi_scan(ssid, slen);
        st = (rc == 0) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
    } else if (code == PIANO_WCN_IOCTL(PIANO_WCN_METHOD_BSS_COUNT)) {
        if (out_len >= sizeof(PianoWcnBssCount)) {
            ((PianoWcnBssCount *)buf)->count = nw_wifi_bss_count();
            st = STATUS_SUCCESS;
            info = sizeof(PianoWcnBssCount);
        } else {
            st = STATUS_BUFFER_TOO_SMALL;
        }
    } else if (code == PIANO_WCN_IOCTL(PIANO_WCN_METHOD_BSS_GET)) {
        if (in_len >= sizeof(PianoWcnBssReq) && out_len >= sizeof(PianoWcnBssInfo)) {
            int idx = ((const PianoWcnBssReq *)buf)->index;
            struct nw_bss_info bss = {};
            if (nw_wifi_bss_get(idx, &bss) == 0) {
                PianoWcnBssInfo *out = (PianoWcnBssInfo *)buf;
                k_memset(out, 0, sizeof(*out));
                k_memcpy(out->bssid, bss.bssid, 6);
                out->ssid_len = bss.ssid_len;
                k_memcpy(out->ssid, bss.ssid, 32);
                out->freq_mhz = bss.freq_mhz;
                out->signal_dbm = bss.signal_dbm;
                out->caps = bss.caps;
                out->beacon_int = bss.beacon_int;
                out->age_ms = bss.age_ms;
                st = STATUS_SUCCESS;
                info = sizeof(PianoWcnBssInfo);
            } else {
                st = STATUS_INVALID_PARAMETER;
            }
        } else {
            st = STATUS_BUFFER_TOO_SMALL;
        }
    } else if (code == PIANO_WCN_IOCTL(PIANO_WCN_METHOD_CONNECT)) {
        if (in_len >= sizeof(PianoWcnConnectReq)) {
            const PianoWcnConnectReq *req = (const PianoWcnConnectReq *)buf;
            size_t slen = req->ssid_len <= 32 ? req->ssid_len : 32;
            const uint8_t *bssid = req->has_bssid ? req->bssid : NULL;
            const char *pass = req->pass_len ? req->pass : NULL;
            size_t plen = req->pass_len <= 64 ? req->pass_len : 64;
            int rc = nw_wifi_connect(req->ssid, slen, bssid, pass, plen);
            st = (rc == 0) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
        } else {
            st = STATUS_BUFFER_TOO_SMALL;
        }
    } else if (code == PIANO_WCN_IOCTL(PIANO_WCN_METHOD_DISCONNECT)) {
        nw_wifi_disconnect();
        st = STATUS_SUCCESS;
    } else if (code == PIANO_WCN_IOCTL(PIANO_WCN_METHOD_TX_REASONS)) {
        if (out_len >= sizeof(PianoWcnTextReply)) {
            PianoWcnTextReply *out = (PianoWcnTextReply *)buf;
            k_memset(out, 0, sizeof(*out));
            nw_wifi_tx_reasons(out->text, sizeof(out->text));
            st = STATUS_SUCCESS;
            info = sizeof(PianoWcnTextReply);
        } else {
            st = STATUS_BUFFER_TOO_SMALL;
        }
    }

    *(NTSTATUS *)((uint8_t *)irp + IRP_STATUS_OFF) = st;
    *(ULONG_PTR *)((uint8_t *)irp + IRP_INFO_OFF) = info;
    IofCompleteRequest(irp, 0);
    return st;
}

extern "C" int PianoWcnRegisterNdis(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath,
                                    PDRIVER_DISPATCH create_close, PDRIVER_DISPATCH ioctl);

extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    static volatile int worker_started = 0;
    if (!worker_started) {
        worker_started = 1;
        HANDLE hThread = NULL;
        NTSTATUS st = PsCreateSystemThread(&hThread, 0x001FFFFF, NULL, NULL, NULL, WcnWorkerThread, NULL);
        if (st == STATUS_SUCCESS && hThread) ZwClose(hThread);
    }
    if (PianoWcnRegisterNdis(DriverObject, RegistryPath, WcnDispatchCreateClose, WcnDispatchIoctl) != 0) {
        UNICODE_STRING dev_name, sym_name;
        RtlInitUnicodeString(&dev_name, (PCWSTR)u"\\Device\\PianoWcn7860");
        RtlInitUnicodeString(&sym_name, (PCWSTR)u"\\DosDevices\\PianoWcn7860");
        PDEVICE_OBJECT dev_obj = NULL;
        if (IoCreateDevice(DriverObject, 0, &dev_name, 0x22, 0, 0, &dev_obj) == STATUS_SUCCESS && dev_obj) {
            IoCreateSymbolicLink(&sym_name, &dev_name);
            PDRIVER_DISPATCH *mj = (PDRIVER_DISPATCH *)((uint8_t *)DriverObject + DRIVER_OBJ_MAJOR_OFF);
            mj[IRP_MJ_CREATE] = WcnDispatchCreateClose;
            mj[IRP_MJ_CLOSE] = WcnDispatchCreateClose;
            mj[14 /* IRP_MJ_DEVICE_CONTROL */] = WcnDispatchIoctl;
        }
    }
    return STATUS_SUCCESS;
}
