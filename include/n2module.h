#ifndef N2_MODULE_H
#define N2_MODULE_H
#include "n2ui.h"

/* x64, default packing. The host resolves these names on each module. */
#ifdef _WIN32
#define N2_EXPORT __declspec(dllexport)
#define N2_CALL __cdecl
#else
#define N2_EXPORT __attribute__((visibility("default")))
#define N2_CALL
#endif
#ifdef __cplusplus
#define N2_ENTRY extern "C" N2_EXPORT
#else
#define N2_ENTRY N2_EXPORT
#endif

typedef N2Result (N2_CALL *N2Phase)(void);
typedef N2Result (N2_CALL *N2Start)(N2Query, N2Owner *);
#endif
