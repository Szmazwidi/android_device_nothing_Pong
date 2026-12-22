// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Pong Project

#include "Counter.h"

#include <dlfcn.h>
#include <errno.h>

// Same C API as the 64-bit QTI sns_direct_channel stub on Pong.
// Only sensors.ssc depends on this library. Keep the vendor transport and
// ownership of channels, handles and shared memory unchanged.
#define PONG_API extern "C" __attribute__((visibility("default")))
PONG_API int sns_direct_channel_open(const char*, uint64_t*);
PONG_API int sns_direct_channel_close(uint64_t);
PONG_API int sns_direct_channel_create(uint64_t, const uint8_t*, int, int*);
PONG_API int sns_direct_channel_config(uint64_t, int, const uint8_t*, int);
PONG_API int sns_direct_channel_delete(uint64_t, int);

namespace {

// Resolve the fixed, vendor-local transport once. Keep it loaded for the
// service lifetime, even when multiple clients register simultaneously.
struct Transport {
    decltype(&sns_direct_channel_open) open;
    decltype(&sns_direct_channel_close) close;
    decltype(&sns_direct_channel_create) create;
    decltype(&sns_direct_channel_config) config;
    decltype(&sns_direct_channel_delete) remove;
};

const Transport& transport() {
    static const Transport api = [] {
        void* lib = dlopen("libsns_direct_channel_stub.so", RTLD_LOCAL | RTLD_NOW);
        if (!lib) return Transport{};
        Transport t{
            .open = reinterpret_cast<decltype(t.open)>(dlsym(lib, "sns_direct_channel_open")),
            .close = reinterpret_cast<decltype(t.close)>(dlsym(lib, "sns_direct_channel_close")),
            .create = reinterpret_cast<decltype(t.create)>(dlsym(lib, "sns_direct_channel_create")),
            .config = reinterpret_cast<decltype(t.config)>(dlsym(lib, "sns_direct_channel_config")),
            .remove = reinterpret_cast<decltype(t.remove)>(dlsym(lib, "sns_direct_channel_delete")),
        };
        if (t.open && t.close && t.create && t.config && t.remove) return t;
        dlclose(lib);
        return Transport{};
    }();
    return api;
}

}  // namespace

int sns_direct_channel_open(const char* uri, uint64_t* handle) {
    auto fn = transport().open;
    return fn ? fn(uri, handle) : -ENOSYS;
}

int sns_direct_channel_close(uint64_t handle) {
    auto fn = transport().close;
    return fn ? fn(handle) : -ENOSYS;
}

int sns_direct_channel_create(uint64_t handle, const uint8_t* settings, int size, int* channel) {
    auto fn = transport().create;
    return fn ? fn(handle, settings, size, channel) : -ENOSYS;
}

int sns_direct_channel_delete(uint64_t handle, int channel) {
    auto fn = transport().remove;
    return fn ? fn(handle, channel) : -ENOSYS;
}

int sns_direct_channel_config(uint64_t handle, int channel, const uint8_t* message, int size) {
    auto fn = transport().config;
    if (!fn) return -ENOSYS;
    return pong::sensors::configure(pong::sensors::measureOffset, fn, handle, channel, message, size);
}
