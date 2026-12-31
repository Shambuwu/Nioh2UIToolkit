#pragma once
#include "n2module.h"
#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
struct Module {
#ifdef _WIN32
    HMODULE handle;
    explicit Module(const char *path) : handle(LoadLibraryA(path)) {}
    template<class T> T get(const char *key) {
        return reinterpret_cast<T>(GetProcAddress(handle, key));
    }
    void close() { CHECK(FreeLibrary(handle)); }
#else
    void *handle;
    explicit Module(const char *path) : handle(dlopen(path, RTLD_NOW | RTLD_LOCAL)) {}
    template<class T> T get(const char *key) {
        return reinterpret_cast<T>(dlsym(handle, key));
    }
    void close() { CHECK(dlclose(handle) == 0); }
#endif
    N2Owner owner = 0;
};
