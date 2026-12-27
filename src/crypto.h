// What Windows has to give mbed TLS, and checksums.
#pragma once
#include <stddef.h>

bool CryptoStart();     // before anything else of mbed TLS, from any thread and as often as you like

struct Sha256;
Sha256* Sha256Start();
void Sha256Add(Sha256* s, const void* data, size_t size);
bool Sha256End(Sha256* s, unsigned char sum[32]);      // frees s. False if it did not work
