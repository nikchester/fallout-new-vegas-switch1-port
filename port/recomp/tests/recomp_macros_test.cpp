// Юнит-тест на Linux для макросов fnv_recomp.h, которые пишут генераторы: слоты кадра в локальных переменных
// (tools/stack_slots.py, tools/esp_slots.py: FNV_SL/SLF/SLD/SLA/SLL, FNV_ESPCHK), FNV_G (tools/recomp.py,
// tools/lift_stubs.py) и эмуляция __rdtsc / __cpuidex / _mm_getcsr / _mm_setcsr. На x86-64 clang считает эти имена
// встроенными функциями, поэтому тест собирается и clang++, и g++. Запуск: tools/test_recomp_macros.sh
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include "../fnv_recomp.h"

extern "C" uintptr_t fnv_guest_base = 0;

uint64_t fnv_host_rdtsc(void) { return 123456789ull; }
void fnv_host_cpuid(int out[4], int leaf, int) { memset(out, 0, 16); if (leaf == 1) out[3] = 1 << 26; }

static int g_traps = 0;
static uint32_t g_trap_addr = 0;
extern "C" void fnv_rtrap(FnvCpu&, uint32_t addr, const char*) { g_traps++; g_trap_addr = addr; }

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

static const uint32_t kLo = 0x10000u, kSize = 0x10000u;

// как тело после tools/esp_slots.py: аргумент [esp+4] и локальная [esp-4] в локальных переменных
static void body_esp(FnvCpu& s)
{
    FNV_ENTER(0x00401000u);
    const uint32_t fnv_esp0 = s.esp; uint32_t sl_e_m04 = 0; uint32_t sl_e_p04 = 0; uint64_t sl_e_m10 = 0;
    FNV_SLA(sl_e_p04, fnv_esp0 + 0x4u);
    s.esp -= 0x10u;
    FNV_SLL(sl_e_m04, fnv_esp0 - 0x4u); FNV_SLL(sl_e_m10, fnv_esp0 - 0x10u);
    CHECK(FNV_SL(sl_e_p04, s.esp + 0x14u, 0x00401000u, 4) == 0x12345678u);
    CHECK(FNV_SL(sl_e_m04, s.esp + 0xcu, 0x00401000u, -4) == 0xdeadbeefu);
    CHECK(FNV_SLD(sl_e_m10, s.esp + 0x0u, 0x00401000u, -16) == 2.5);
    FNV_SL(sl_e_m04, s.esp + 0xcu, 0x00401000u, -4) = 5u;          // в локальной, не в памяти гостя
    CHECK(sl_e_m04 == 5u && M32(fnv_esp0 - 4u) == 0xdeadbeefu);
    FNV_SLF(sl_e_m04, s.esp + 0xcu, 0x00401000u, -4) = 1.5f;
    CHECK(sl_e_m04 == 0x3fc00000u);
    FNV_SLF(sl_e_m04, s.esp + 0xcu, 0x00401000u, -4) += 1.0f;
    CHECK(FNV_SLF(sl_e_m04, s.esp + 0xcu, 0x00401000u, -4) == 2.5f);
    FNV_ESPCHK(fnv_esp0, 16, 0x00401020u);                          // esp там, где сказал анализ
    CHECK(g_traps == 0);
    s.esp += 4u;
    FNV_ESPCHK(fnv_esp0, 16, 0x00401030u);                          // нет
    CHECK(g_traps == 1 && g_trap_addr == 0x00401030u);
    s.esp = fnv_esp0;
}

// как тело после tools/stack_slots.py: [ebp + 8] и [ebp - 4]
static void body_ebp(FnvCpu& s)
{
    uint32_t sl_m04 = 0; uint32_t sl_p08 = 0;
    PUSH(s.ebp); s.ebp = s.esp; PUSH(s.ecx);
    FNV_SLA(sl_p08, s.ebp + 0x8u); FNV_SLL(sl_m04, s.ebp - 0x4u);
    CHECK(FNV_SL(sl_p08, s.ebp + 0x8u, 0x00402000u, +8) == 0x12345678u);
    CHECK(FNV_SL(sl_m04, s.ebp - 0x4u, 0x00402000u, -4) == 0x0badf00du);   // то, что положил push ecx
    s.esp = s.ebp; s.ebp = POP();
}

int main()
{
    uint8_t* mem = (uint8_t*)mmap(nullptr, kSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) { perror("mmap"); return 1; }
    fnv_guest_base = (uintptr_t)mem - kLo;

    // FNV_G: хост-адрес гостевого адреса, как в Interlocked* и memcpy подъёмных функций
    *(uint32_t*)FNV_G(kLo + 0x10u) = 7u;
    CHECK(M32(kLo + 0x10u) == 7u);
    CHECK(__atomic_add_fetch((uint32_t*)FNV_G(kLo + 0x10u), 1u, __ATOMIC_SEQ_CST) == 8u);
    double d = 0;
    memcpy(&d, (const uint8_t*)FNV_G(kLo + 0x20u), 8);
    CHECK(d == 0.0);
    CHECK(FNV_G(kLo) == (uintptr_t)mem);

    // эмуляция intrinsics
    CHECK(__rdtsc() == 123456789ull);
    int r[4];
    __cpuidex(r, 1, 0);
    CHECK(r[3] == (1 << 26));
    CHECK(_mm_getcsr() == 0x1f80u);
    _mm_setcsr(0x9fc0u);
    CHECK(_mm_getcsr() == 0x9fc0u);

    FnvCpu s = {};
    s.esp = kLo + 0x8000u;
    M32(s.esp + 4u) = 0x12345678u;
    M32(s.esp - 4u) = 0xdeadbeefu;
    MD(s.esp - 0x10u) = 2.5;
    body_esp(s);
    CHECK(s.esp == kLo + 0x8000u);

    s.ecx = 0x0badf00du;
    M32(s.esp + 4u) = 0x12345678u;                                  // [ebp + 8] после push ebp
    body_ebp(s);
    CHECK(s.esp == kLo + 0x8000u);

    if (g_fail) { printf("%d checks failed\n", g_fail); return 1; }
    printf("recomp macros: all checks passed\n");
    return 0;
}
