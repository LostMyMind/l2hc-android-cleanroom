// Dump a symbol table from a shared library by absolute address.
// Usage: dump_table <so> <symbol> <count> <out_bin>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv) {
    if (argc < 5) { printf("usage: %s <so> <symbol> <count> <out>\n", argv[0]); return 2; }
    void* h = dlopen(argv[1], RTLD_NOW);
    if (!h) { printf("dlopen FAIL %s\n", dlerror()); return 3; }
    void* sym = dlsym(h, argv[2]);
    if (!sym) { printf("dlsym FAIL %s\n", argv[2]); return 4; }
    int n = atoi(argv[3]);
    FILE* f = fopen(argv[4], "wb");
    if (!f) { printf("fopen FAIL\n"); return 5; }
    fwrite(sym, 4, n, f);   // dump as float32 words
    fclose(f);
    printf("dumped %s[%d] from %s -> %s\n", argv[2], n, argv[1], argv[4]);
    return 0;
}
