#ifndef SHOP_PLATFORM_H
#define SHOP_PLATFORM_H

/*
 * Cross-platform feature macros and helpers for:
 *   - macOS (Apple Silicon / Intel) via Homebrew
 *   - Linux / Windows 11 WSL2 Ubuntu
 */
#if defined(__APPLE__)
#  ifndef _DARWIN_C_SOURCE
#    define _DARWIN_C_SOURCE 1
#  endif
#else
#  ifndef _DEFAULT_SOURCE
#    define _DEFAULT_SOURCE 1
#  endif
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#endif

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#ifdef __APPLE__
#  define SHOP_OS_NAME "macOS"
#elif defined(__linux__)
#  define SHOP_OS_NAME "Linux"
#else
#  define SHOP_OS_NAME "POSIX"
#endif

#if defined(__aarch64__) || defined(__arm64__)
#  define SHOP_ARCH_NAME "arm64"
#elif defined(__x86_64__) || defined(_M_X64)
#  define SHOP_ARCH_NAME "x86_64"
#else
#  define SHOP_ARCH_NAME "unknown"
#endif

/* Thread-safe localtime into caller-owned tm. */
struct tm *shop_localtime(const time_t *t, struct tm *out);

/* Single-instance advisory lock (fcntl). Returns false if held by another process. */
bool shop_file_lock_exclusive(int fd);
void shop_file_unlock(int fd);

#endif /* SHOP_PLATFORM_H */
