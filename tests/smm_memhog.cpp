#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>

int main(int argc, char** argv) {
    size_t mb = (argc >= 2) ? static_cast<size_t>(std::atoi(argv[1])) : 320;
    if (mb < 16) mb = 16;
    if (mb > 2048) mb = 2048;
    const size_t bytes = mb * 1024ULL * 1024ULL;
    void* buf = VirtualAlloc(nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf) return 2;
    auto* p = static_cast<unsigned char*>(buf);
    // Touch every 4 KiB page so Windows commits it into the active Working Set
    for (size_t off = 0; off < bytes; off += 4096) {
        uint64_t sig = static_cast<uint64_t>(off) ^ 0xA5A55A5A12345678ULL;
        std::memcpy(p + off, &sig, sizeof(sig));
    }
    // Optional ready-file signal
    if (argc >= 3 && argv[2] && argv[2][0]) {
        FILE* f = std::fopen(argv[2], "w");
        if (f) { std::fprintf(f, "%lu\n", static_cast<unsigned long>(GetCurrentProcessId())); std::fclose(f); }
    }
    // Stay resident until terminated by the LBBDSA harness
    Sleep(90000);
    VirtualFree(buf, 0, MEM_RELEASE);
    return 0;
}
