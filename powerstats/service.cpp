// SPDX-License-Identifier: Apache-2.0
#include "PowerStats.h"

#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <cstdlib>

int main() {
    using pong::residency::PowerStats;
    ABinderProcess_setThreadPoolMaxThreadCount(0);
    const auto service = ndk::SharedRefBase::make<PowerStats>();
    const std::string name = std::string(PowerStats::descriptor) + "/default";
    if (AServiceManager_addService(service->asBinder().get(), name.c_str()) != STATUS_OK) {
        return EXIT_FAILURE;
    }
    ABinderProcess_joinThreadPool();
    return EXIT_FAILURE;
}
