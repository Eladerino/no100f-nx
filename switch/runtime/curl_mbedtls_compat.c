// Compatibility shims for libcurl's mbed TLS references.
//
// switch-curl 7.69.1 was built against portlibs mbed TLS 2.28.10, so
// libcurl.a references the 2.x names (the `_ret`-suffixed hash API) and
// mbedtls_net_send. The tree builds mbed TLS 3.6.7 via FetchContent,
// where the hash API was renamed in 3.0 (the `_ret` suffix was dropped;
// see include/mbedtls/compat-2.x.h) and NET_C is off, so neither the
// old names nor net_send exist in the 3.6.7 archives. This file supplies
// the eight missing symbols on top of 3.6.7: seven one-line forwards to
// the renamed functions, and a net_send mirroring the net_recv shim in
// horizon_mbedtls.c.
//
// Do NOT include compat-2.x.h here: its macros would rename this file's
// own definitions back to the new names. The `_ret` prototypes below are
// declared here because 3.6.7's md5.h/sha256.h do not declare them.
//
// Only libcurl.a consumes these symbols; the runtime TLS path
// (network_ssl.cpp) never calls them. No config change, no second
// mbed TLS, no TLS-path change.

#include <errno.h>
#include <stddef.h>
#include <sys/socket.h>

#include <mbedtls/build_info.h>
#include <mbedtls/md5.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>

// 2.x prototypes, declared here because 3.6.7 does not declare them.
int mbedtls_md5_starts_ret(mbedtls_md5_context *ctx);
int mbedtls_md5_update_ret(mbedtls_md5_context *ctx,
                           const unsigned char *input,
                           size_t ilen);
int mbedtls_md5_finish_ret(mbedtls_md5_context *ctx,
                           unsigned char output[16]);
int mbedtls_sha256_starts_ret(mbedtls_sha256_context *ctx, int is224);
int mbedtls_sha256_update_ret(mbedtls_sha256_context *ctx,
                              const unsigned char *input,
                              size_t ilen);
int mbedtls_sha256_finish_ret(mbedtls_sha256_context *ctx,
                              unsigned char *output);
int mbedtls_sha256_ret(const unsigned char *input,
                       size_t ilen,
                       unsigned char *output,
                       int is224);

int mbedtls_md5_starts_ret(mbedtls_md5_context *ctx)
{
    return mbedtls_md5_starts(ctx);
}

int mbedtls_md5_update_ret(mbedtls_md5_context *ctx,
                           const unsigned char *input,
                           size_t ilen)
{
    return mbedtls_md5_update(ctx, input, ilen);
}

int mbedtls_md5_finish_ret(mbedtls_md5_context *ctx,
                           unsigned char output[16])
{
    return mbedtls_md5_finish(ctx, output);
}

int mbedtls_sha256_starts_ret(mbedtls_sha256_context *ctx, int is224)
{
    return mbedtls_sha256_starts(ctx, is224);
}

int mbedtls_sha256_update_ret(mbedtls_sha256_context *ctx,
                              const unsigned char *input,
                              size_t ilen)
{
    return mbedtls_sha256_update(ctx, input, ilen);
}

int mbedtls_sha256_finish_ret(mbedtls_sha256_context *ctx,
                              unsigned char *output)
{
    return mbedtls_sha256_finish(ctx, output);
}

int mbedtls_sha256_ret(const unsigned char *input,
                       size_t ilen,
                       unsigned char *output,
                       int is224)
{
    return mbedtls_sha256(input, ilen, output, is224);
}

// Same contract as net_sockets.c's version and the net_recv shim in
// horizon_mbedtls.c: bytes written, or an mbed TLS error.
int mbedtls_net_send(void *ctx, const unsigned char *buf, size_t len)
{
    const int fd = ((mbedtls_net_context *)ctx)->fd;
    if (fd < 0) {
        return MBEDTLS_ERR_NET_INVALID_CONTEXT;
    }
    // MSG_NOSIGNAL, as the runtime's own SendSslSocket does on Switch
    // (network_ssl.cpp): the process installs no SIGPIPE handler, so a
    // plain send() on a reset connection would kill it instead of
    // returning EPIPE.
    const ssize_t ret = send(fd, buf, len, MSG_NOSIGNAL);
    if (ret >= 0) {
        return (int)ret;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    }
    if (errno == EPIPE || errno == ECONNRESET) {
        return MBEDTLS_ERR_NET_CONN_RESET;
    }
    return MBEDTLS_ERR_NET_SEND_FAILED;
}
