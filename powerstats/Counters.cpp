// SPDX-License-Identifier: Apache-2.0
#include "PowerStats.h"

#include <fcntl.h>
#include <unistd.h>

namespace pong::residency {

void readCounters(Source source, Sample& sample) {
    const char* path = source == Source::Rpmh
            ? "/sys/module/soc_sleep_stats/soc_sleep/nt_rpmh_stats"
            : "/sys/module/soc_sleep_stats/rpmh_stats/nt_master_stats";
    const int fd = TEMP_FAILURE_RETRY(open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
    if (fd < 0) return;
    // The Pong driver emits at most ten short rows in a single sysfs page.
    char buf[4096];
    const ssize_t len = TEMP_FAILURE_RETRY(read(fd, buf, sizeof(buf)));
    close(fd);
    if (len <= 0 || static_cast<size_t>(len) >= sizeof(buf)) return;
    parse(source, std::string_view(buf, static_cast<size_t>(len)), sample);
}

}  // namespace pong::residency
