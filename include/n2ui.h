#ifndef N2UI_H
#define N2UI_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define N2UI_VERSION 1u
typedef uint64_t N2Owner;
typedef int32_t N2Result;
enum { N2_OK, N2_INVALID, N2_VERSION, N2_DUPLICATE, N2_MISSING, N2_BUSY, N2_FAILURE };
enum { N2_TOGGLE = 1, N2_CHOICE, N2_BUTTON };

typedef void (*N2Change)(void *context, uint32_t value);
typedef struct {
    const char *id, *label;
    uint32_t kind, initial, count;
    const char *const *choices;
    N2Change change;
    void *context;
} N2Element;
typedef struct {
    const char *id, *title;
    uint32_t count;
    const N2Element *elements;
} N2Page;
typedef struct {
    const char *id;
    uint32_t count;
    const N2Page *pages;
} N2Mod;

typedef struct {
    uint32_t version, size;
    N2Result (*attach)(const N2Mod *, N2Owner *);
    N2Result (*detach)(N2Owner);
} N2Api;
typedef N2Result (*N2Query)(uint32_t version, uint32_t size, const N2Api **out);

#ifdef __cplusplus
}
#endif
#endif
