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
    // Touch every 4 KiB page with unique non-deduplicatable signatures so Windows keeps them resident
    uint64_t pidSeed = static_cast<uint64_t>(GetCurrentProcessId()) * 0x9E3779B97F4A7C15ULL;
    for (size_t off = 0; off < bytes; off += 4096) {
        uint64_t sig = (static_cast<uint64_t>(off) ^ pidSeed) ^ 0xA5A55A5A12345678ULL;
        std::memcpy(p + off, &sig, sizeof(sig));
    }
    // Optional real Windows kernel handle allocation (mimics leaking processes with thousands of handles)
    size_t numHandles = (argc >= 4) ? static_cast<size_t>(std::atoi(argv[3])) : 0;
    if (numHandles > 12000) numHandles = 12000;
    std::vector<HANDLE> heldHandles;
    heldHandles.reserve(numHandles);
    for (size_t i = 0; i < numHandles; ++i) {
        HANDLE h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (h) heldHandles.push_back(h);
    }
    // Optional ready-file signal
    if (argc >= 3 && argv[2] && argv[2][0] && std::strcmp(argv[2], "-") != 0) {
        FILE* f = std::fopen(argv[2], "w");
        if (f) {
            std::fprintf(f, "%lu %zu %zu\n", static_cast<unsigned long>(GetCurrentProcessId()), mb, heldHandles.size());
            std::fclose(f);
        }
    }
    // Stay resident until terminated by the LBBDSA harness
    Sleep(120000);
    for (HANDLE h : heldHandles) CloseHandle(h);
    VirtualFree(buf, 0, MEM_RELEASE);
    return 0;
}
