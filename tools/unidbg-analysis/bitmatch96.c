// Plan B Step 0: parameterized frame-level differential test.
// Same deterministic PCM is fed to the Huawei and clean-room encoders.
// Usage: bitmatch96 <huawei_so> <clean_so> <rate> <frame> <bitrate> <out_h> <out_c>
// ABI structs are copied from .cache/bitmatch_test.c (VendorParams / VendorIo),
// already proven to drive both .so files on this device.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct {
    int32_t rate;
    int16_t bits;
    int16_t channels;
    int16_t frame;
    int16_t bitrate;
    int16_t reserved[2];
} __attribute__((packed)) Params;

typedef struct {
    void* in;
    int in_bytes;
    int pad0;
    void* out;
    int out_bytes;
    uint8_t tail[56];
} __attribute__((aligned(8))) Io;

typedef int (*GetSize)(uint32_t*);
typedef int (*InitFn)(void**, void*, uint32_t);
typedef int (*ParamFn)(void*, const void*);
typedef int (*ApplyFn)(void*, void*);

static int encode_one(const char* so, const uint8_t* pcm, uint32_t pcm_bytes,
                      const Params* p, uint8_t* out, uint32_t cap, const char* tag) {
    void* h = dlopen(so, RTLD_NOW);
    if (!h) { printf("[%s] dlopen FAIL: %s\n", tag, dlerror()); return -1; }
    GetSize gs = (GetSize)dlsym(h, "AudioL2hcEncGetSize");
    InitFn ini = (InitFn)dlsym(h, "AudioL2hcEncInit");
    ParamFn set = (ParamFn)dlsym(h, "AudioL2hcEncSetParam");
    ApplyFn app = (ApplyFn)dlsym(h, "AudioL2hcEncApply");
    if (!gs || !ini || !set || !app) { printf("[%s] dlsym FAIL\n", tag); return -2; }
    uint32_t sz = 0;
    int rc = gs(&sz);
    printf("[%s] GetSize rc=%d size=%u\n", tag, rc, sz);
    if (rc != 0 || sz == 0 || sz > (32u << 20)) return -3;
    void* block = NULL;
    if (posix_memalign(&block, 64, (sz + 63) & ~(size_t)63) != 0) return -4;
    memset(block, 0, sz);
    void* st = NULL;
    rc = ini(&st, block, sz);
    printf("[%s] Init rc=%d\n", tag, rc);
    if (rc != 0) { free(block); dlclose(h); return -5; }
    rc = set(st, (const void*)p);
    printf("[%s] SetParam rc=%d (rate=%d frame=%d bitrate=%d)\n", tag, rc,
           p->rate, p->frame, p->bitrate);
    if (rc != 0) { free(block); dlclose(h); return -6; }
    Io io; memset(&io, 0, sizeof(io));
    io.in = (void*)pcm; io.in_bytes = (int)pcm_bytes; io.out = out;
    memset(out, 0, cap);
    rc = app(st, &io);
    printf("[%s] Apply rc=%d out_bytes=%d\n", tag, rc, io.out_bytes);
    if (rc != 0) { free(block); dlclose(h); return -7; }
    dlclose(h);
    free(block);
    return io.out_bytes;
}

static void dump(const char* path, const uint8_t* d, int n) {
    FILE* f = fopen(path, "wb");
    if (!f) { printf("dump FAIL %s\n", path); return; }
    if (n > 0) fwrite(d, 1, (size_t)n, f);
    fclose(f);
}

static void head_info(const uint8_t* d, int n, const char* tag) {
    if (n < 3) return;
    uint32_t h7 = d[0] >> 1;
    printf("[%s] head: %02x %02x %02x %02x  header7=0x%02x sr_idx=%u ch=%u fl_idx=%u low_br=%u\n",
           tag, d[0], d[1], d[2], d[3], h7, (h7 >> 3) & 3u,
           (h7 >> 2) & 1u, h7 & 3u, d[0] & 1u);
}

int main(int argc, char** argv) {
    if (argc != 8) {
        printf("usage: %s <huawei_so> <clean_so> <rate> <frame> <bitrate> <out_h> <out_c>\n", argv[0]);
        return 2;
    }
    const int rate = atoi(argv[3]);
    const int N = atoi(argv[4]);
    const int bitrate = atoi(argv[5]);
    if (N <= 0 || N > 1920) return 2;

    // Deterministic 24-bit packed stereo PCM, same generator as bitmatch_test.c,
    // extended to N samples. Both encoders receive this exact buffer.
    static uint8_t pcm[1920 * 2 * 3];
    for (int i = 0; i < N; i++) {
        double t = (double)i / (double)rate;
        double f1 = getenv("F1") ? atof(getenv("F1")) : 440.0;
        double f2 = getenv("F2") ? atof(getenv("F2")) : 1200.0;
        double a1 = getenv("A1") ? atof(getenv("A1")) : 0.5;
        double a2 = getenv("A2") ? atof(getenv("A2")) : 0.3;
        double s_l = sin(2.0 * M_PI * f1 * t) * a1 + sin(2.0 * M_PI * f2 * t) * a2;
        double f1r = getenv("F1R") ? atof(getenv("F1R")) : f1;
        double f2r = getenv("F2R") ? atof(getenv("F2R")) : 800.0;
        double s_r = cos(2.0 * M_PI * f1r * t) * a1 + cos(2.0 * M_PI * f2r * t) * a2;
        int32_t v_l = (int32_t)(s_l * 8388600.0);
        int32_t v_r = (int32_t)(s_r * 8388600.0);
        pcm[i*6+0] = v_l & 0xff;       pcm[i*6+1] = (v_l>>8)&0xff; pcm[i*6+2] = (v_l>>16)&0xff;
        pcm[i*6+3] = v_r & 0xff;       pcm[i*6+4] = (v_r>>8)&0xff; pcm[i*6+5] = (v_r>>16)&0xff;
    }
    Params p; memset(&p, 0, sizeof(p));
    p.rate = rate; p.bits = 24; p.channels = 2; p.frame = (int16_t)N;
    p.bitrate = (int16_t)bitrate;

    printf("=== CASE rate=%d frame=%d bitrate=%d pcm_bytes=%u ===\n",
           rate, N, bitrate, (unsigned)(N * 2 * 3));
    static uint8_t oh[16384] __attribute__((aligned(8)));
    static uint8_t oc[16384] __attribute__((aligned(8)));
    int n1 = encode_one(argv[1], pcm, (uint32_t)(N * 2 * 3), &p, oh, sizeof(oh), "HUAWEI");
    int n2 = encode_one(argv[2], pcm, (uint32_t)(N * 2 * 3), &p, oc, sizeof(oc), "CLEAN ");
    printf("frame sizes: huawei=%d clean=%d\n", n1, n2);
    dump(argv[6], oh, n1 > 0 ? n1 : 0);
    dump(argv[7], oc, n2 > 0 ? n2 : 0);
    if (n1 <= 0 || n2 <= 0) { printf("RESULT: ENCODE FAILED (h=%d c=%d)\n", n1, n2); return 0; }
    head_info(oh, n1, "HUAWEI");
    head_info(oc, n2, "CLEAN ");
    printf("[HUAWEI] tail: "); for (int i = n1 - 8; i >= 0 && i < n1; i++) printf("%02x ", oh[i]); printf("\n");
    printf("[CLEAN ] tail: "); for (int i = n2 - 8; i >= 0 && i < n2; i++) printf("%02x ", oc[i]); printf("\n");
    if (n1 != n2) { printf("RESULT: FRAME SIZE MISMATCH -> branch A/C\n"); return 0; }
    int diff = 0, first = -1;
    for (int i = 0; i < n1; i++) if (oh[i] != oc[i]) { diff++; if (first < 0) first = i; }
    printf("DIFF bytes: %d / %d, first at offset %d\n", diff, n1, first);
    for (int s = 0; s < n1; s += 40) {
        int e = s + 40 < n1 ? s + 40 : n1, d = 0;
        for (int i = s; i < e; i++) if (oh[i] != oc[i]) d++;
        printf("  [%4d-%4d] %d/%d diff\n", s, e - 1, d, e - s);
    }
    printf("RESULT: %s\n", diff == 0 ? "BIT-EXACT" : "DIFFERENT");
    return 0;
}
