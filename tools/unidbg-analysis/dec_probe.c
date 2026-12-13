// Probe Huawei libl2hc.so decoder ABI, then decode a dumped L2HC frame back to PCM.
// Usage: dec_probe <decoder_so> <frame_bin> <out_pcm> <rate> <frame> <bitrate>
// The decoder ABI is derived from disassembly of libl2hc.so:0x4c944-0x4cf00.
// This is a pure test harness: no product code, no APK, no main merge.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int (*GetSize)(uint32_t*);
typedef int (*InitFn)(void**, void*, uint32_t);
typedef int (*ParamFn)(void*, const void*);
typedef int (*ApplyFn)(void*, void*);

// Encoder-style params (Params in bitmatch96.c): rate,bits,ch,frame,bitrate,resv[2]
typedef struct {
    int32_t rate;
    int16_t bits;
    int16_t channels;
    int16_t frame;
    int16_t bitrate;
    int16_t reserved[2];
} __attribute__((packed)) Params;

// Decoder-style param candidate: setparam reads param+4 (int16) -> bitmask check.
// We keep the encoder layout and brute-force selected fields.
typedef struct {
    int32_t rate;
    int16_t bits;
    int16_t channels;
    int16_t frame;
    int16_t bitrate;
    int16_t reserved[2];
} __attribute__((packed)) DParam;

typedef struct {
    void*   in;        // 0x00
    int32_t in_bytes;  // 0x08
    int32_t pad0;      // 0x0c
    void*   out;       // 0x10
    int32_t out_bytes; // 0x18
    uint8_t tail[56];
} __attribute__((aligned(8))) Io;

static void* load_lib(const char* path, void** h_out,
                      GetSize* gs, InitFn* ini, ParamFn* set, ApplyFn* app) {
    void* h = dlopen(path, RTLD_NOW);
    if (!h) { printf("dlopen FAIL: %s\n", dlerror()); return NULL; }
    *gs  = (GetSize)dlsym(h, "AudioL2hcDecGetSize");
    *ini = (InitFn)dlsym(h, "AudioL2hcDecInit");
    *set = (ParamFn)dlsym(h, "AudioL2hcDecSetParam");
    *app = (ApplyFn)dlsym(h, "AudioL2hcDecApply");
    if (!*gs || !*ini || !*set || !*app) { printf("dlsym FAIL\n"); return NULL; }
    *h_out = h;
    return h;
}

int main(int argc, char** argv) {
    if (argc < 4) {
        printf("usage: %s <decoder_so> <frame_bin> <out_pcm> [rate frame bitrate]\n", argv[0]);
        return 2;
    }
    const char* so = argv[1];
    const char* frame_path = argv[2];
    const char* pcm_path = argv[3];
    int rate = argc > 4 ? atoi(argv[4]) : 96000;
    int N    = argc > 5 ? atoi(argv[5]) : 960;
    int br   = argc > 6 ? atoi(argv[6]) : 320;

    // Read coded frame.
    static uint8_t frame[16384];
    FILE* f = fopen(frame_path, "rb");
    if (!f) { printf("open frame FAIL %s\n", frame_path); return 2; }
    size_t frame_len = fread(frame, 1, sizeof(frame), f);
    fclose(f);
    printf("frame bytes=%u\n", (unsigned)frame_len);

    void* h = NULL;
    GetSize gs = 0; InitFn ini = 0; ParamFn set = 0; ApplyFn app = 0;
    if (!load_lib(so, &h, &gs, &ini, &set, &app)) return 3;
    uint32_t sz = 0;
    printf("GetSize rc=%d size=%u\n", gs(&sz), sz);
    if (sz == 0 || sz > (1u<<20)) return 3;
    void* block = NULL;
    if (posix_memalign(&block, 64, (sz + 63) & ~(size_t)63) != 0) return 3;
    memset(block, 0, sz);

    // Phase A: probe param+4 (int16) values for a rc=0 SetParam.
    // The disasm computes: v = (int16)(param+4); m=(v+32); mask bits;
    // accepts when (1u << idx) & 0x1c1, idx in {0,6,7,8}.
    static const int16_t candidates[] = {
        24, 16, 32, 0, -24, -25, -26, -32,
        0, 1, 2, 3, 4, 5, 6, 7, 8,
        -8, -7, -6, -5, -4, -3, -2, -1,
        480, 960, 44100, 48000, 96000, 320, 640, 960
    };
    int best_field = 0, found = 0;
    for (unsigned i = 0; i < sizeof(candidates)/sizeof(candidates[0]); i++) {
        void* st = NULL;
        memset(block, 0, sz);
        int rc = ini(&st, block, sz);
        if (rc != 0) { printf("Init FAIL rc=%d\n", rc); continue; }
        DParam p; memset(&p, 0, sizeof(p));
        p.rate = rate; p.bits = 24; p.channels = 2; p.frame = N; p.bitrate = br;
        // Try writing candidate into each 16-bit slot.
        for (int slot = 0; slot < 6 && !found; slot++) {
            int16_t* slots = &p.bits; // bits,channels,frame,bitrate,resv0,resv1
            int16_t orig = slots[slot];
            slots[slot] = candidates[i];
            int prc = set(st, &p);
            if (prc == 0) { best_field = slot; found = 1; }
            slots[slot] = orig;
        }
        if (found) { printf("SetParam OK: field[%d] <- %d\n", best_field, candidates[i]); break; }
    }
    if (!found) { printf("SetParam: NO candidate worked; abort\n"); free(block); dlclose(h); return 4; }

    // Phase B: decode with the discovered param, using the working candidate value.
    // Reconstruct exact param that worked.
    void* st = NULL; memset(block, 0, sz);
    int rc = ini(&st, block, sz);
    printf("Init rc=%d\n", rc);
    if (rc != 0) { free(block); dlclose(h); return 5; }
    DParam p; memset(&p, 0, sizeof(p));
    p.rate = rate; p.bits = 24; p.channels = 2; p.frame = N; p.bitrate = br;
    int16_t* slots = &p.bits;
    // We only recorded slot index; re-run the same sweep quickly to record value.
    for (unsigned i = 0; i < sizeof(candidates)/sizeof(candidates[0]); i++) {
        int16_t orig = slots[best_field];
        slots[best_field] = candidates[i];
        // fresh init for a clean state each probe
        void* st2 = NULL; memset(block, 0, sz); ini(&st2, block, sz);
        if (set(st2, &p) == 0) {
            slots[best_field] = candidates[i];
            printf("Decoder param: rate=%d bits=%d ch=%d frame=%d br=%d resv=%d/%d\n",
                   p.rate, p.bits, p.channels, p.frame, p.bitrate, p.reserved[0], p.reserved[1]);
            break;
        }
        slots[best_field] = orig;
    }
    rc = set(st, &p);
    printf("SetParam(final) rc=%d\n", rc);

    static uint8_t pcm[1920*2*4];
    memset(pcm, 0, sizeof(pcm));
    Io io; memset(&io, 0, sizeof(io));
    io.in = frame; io.in_bytes = (int32_t)frame_len;
    io.out = pcm; io.out_bytes = 0;
    rc = app(st, &io);
    printf("DecApply rc=%d out_bytes=%d\n", rc, io.out_bytes);
    if (rc == 0 && io.out_bytes > 0) {
        FILE* of = fopen(pcm_path, "wb");
        if (of) { fwrite(pcm, 1, io.out_bytes, of); fclose(of); printf("wrote %s\n", pcm_path); }
        // Dump first samples as 24-bit little-endian signed.
        printf("first 8 samples (24-bit LE): ");
        for (int i = 0; i < 8 && i*3+2 < io.out_bytes; i++) {
            int32_t v = (int32_t)pcm[i*3] | ((int32_t)pcm[i*3+1]<<8) |
                        ((int32_t)(int8_t)pcm[i*3+2]<<16);
            printf("%d ", v);
        }
        printf("\n");
    }
    free(block); dlclose(h);
    return 0;
}
