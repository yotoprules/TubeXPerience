#include <winsock2.h>
#include <windows.h>
#include "psa/crypto.h"
#include "mbedtls/platform.h"
#include "mbedtls/threading.h"
#include "crypto.h"

static int InitLock(CRITICAL_SECTION* c) { InitializeCriticalSection(c); return 0; }
static void FreeLock(CRITICAL_SECTION* c) { DeleteCriticalSection(c); }
static int Lock(CRITICAL_SECTION* c) { EnterCriticalSection(c); return 0; }
static int Unlock(CRITICAL_SECTION* c) { LeaveCriticalSection(c); return 0; }
static int NoSignal(int*) { return MBEDTLS_ERR_THREADING_USAGE_ERROR; }
static int InitSignal(int*) { return 0; }
static void FreeSignal(int*) {}
static int NoWait(int*, CRITICAL_SECTION*) { return MBEDTLS_ERR_THREADING_USAGE_ERROR; }

// RtlGenRandom, which has only this name in XP's advapi32.dll.
extern "C" BOOLEAN NTAPI SystemFunction036(PVOID buffer, ULONG length);

extern "C" int mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t flags, size_t* bits,
                                            unsigned char* output, size_t size) {
    if (flags) return PSA_ERROR_NOT_SUPPORTED;
    if (!SystemFunction036(output, (ULONG)size)) return PSA_ERROR_INSUFFICIENT_ENTROPY;
    *bits = 8 * size;
    return 0;
}

bool CryptoStart() {
    static volatile LONG state;        // 0: nobody was here, 1: a thread is at it, 2: ready, 3: it does not work
    if (InterlockedCompareExchange(&state, 1, 0) == 0) {
        mbedtls_threading_set_alt(InitLock, FreeLock, Lock, Unlock, InitSignal, FreeSignal, NoSignal, NoSignal, NoWait);
        InterlockedExchange(&state, psa_crypto_init() == PSA_SUCCESS ? 2 : 3);
    }
    while (state == 1) Sleep(1);
    return state == 2;
}

struct Sha256 { psa_hash_operation_t o; bool ok; };

Sha256* Sha256Start() {
    Sha256* s = new Sha256;
    s->o = psa_hash_operation_init();
    s->ok = CryptoStart() && psa_hash_setup(&s->o, PSA_ALG_SHA_256) == PSA_SUCCESS;
    return s;
}

void Sha256Add(Sha256* s, const void* data, size_t size) {
    s->ok = s->ok && psa_hash_update(&s->o, (const unsigned char*)data, size) == PSA_SUCCESS;
}

bool Sha256End(Sha256* s, unsigned char sum[32]) {
    size_t n = 0;
    bool ok = s->ok && psa_hash_finish(&s->o, sum, 32, &n) == PSA_SUCCESS && n == 32;
    psa_hash_abort(&s->o);
    delete s;
    return ok;
}
