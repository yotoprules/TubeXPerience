// The kinds of locks that mbed TLS uses, see crypto.cpp. mbed TLS wants this file to have this name.
#pragma once
#include <winsock2.h>
#include <windows.h>

typedef CRITICAL_SECTION mbedtls_platform_mutex_t;
typedef int mbedtls_platform_condition_variable_t;     // it has them, but does not use them itself
