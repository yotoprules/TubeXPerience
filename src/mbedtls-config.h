// What TubeXPerience uses of mbed TLS 4.1: a client for TLS 1.2 and 1.3. What that needs of the
// cryptography is in crypto-config.h.
#ifndef TXP_MBEDTLS_CONFIG_H
#define TXP_MBEDTLS_CONFIG_H

#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_SSL_PROTO_TLS1_3
#define MBEDTLS_SSL_TLS1_3_KEY_EXCHANGE_MODE_EPHEMERAL_ENABLED
// Some boxes between us and the server let TLS 1.3 through only if it looks like 1.2.
#define MBEDTLS_SSL_TLS1_3_COMPATIBILITY_MODE
#define MBEDTLS_SSL_KEEP_PEER_CERTIFICATE
#define MBEDTLS_SSL_SERVER_NAME_INDICATION
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#define MBEDTLS_SSL_IN_CONTENT_LEN 16384
#define MBEDTLS_SSL_OUT_CONTENT_LEN 4096

#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_X509_RSASSA_PSS_SUPPORT
// XP's ws2_32.dll has no inet_pton. This makes x509_crt.c use its own.
#define MBEDTLS_TEST_SW_INET_PTON
// No MBEDTLS_HAVE_TIME_DATE: old PCs often have a wrong clock, so the dates in
// certificates are not checked. Names and signatures are.

#endif
