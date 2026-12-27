#pragma once

#define STARBOOT_VERSION_MAJOR 2
#define STARBOOT_VERSION_MINOR 0
#define STARBOOT_VERSION_PATCH 0
#define STARBOOT_VERSION_BUILD 0

#define STARBOOT_VERSION_STR   "2.0.0"
#define STARBOOT_VERSION_WSTR  L"2.0.0"
#define STARBOOT_VERSION_QUAD  "2.0.0.0"
#define STARBOOT_VERSION_WQUAD L"2.0.0.0"

#if defined(_WIN64) || defined(__x86_64__) || defined(__aarch64__)
#define STARBOOT_ARCH_STR  "x64"
#define STARBOOT_ARCH_WSTR L"x64"
#else
#define STARBOOT_ARCH_STR  "x86"
#define STARBOOT_ARCH_WSTR L"x86"
#endif

#define STARBOOT_APP_TITLE L"StarBoot v" STARBOOT_VERSION_WSTR L" (" STARBOOT_ARCH_WSTR L") \x2014 Resilient Boot & Recovery Toolkit"
