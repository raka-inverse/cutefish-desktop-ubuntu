// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <systemd/sd-bus.h>
#include <systemd/sd-login.h>

#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <memory>
#include <string>

#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>

namespace cutefish::portal {

class CompositorAuthorization
{
public:
    static constexpr const char *executable =
            "/usr/bin/cutefish-compositor";

    static bool verifyIdentity(sd_bus *bus, const std::string &sender)
    {
        if (!bus || sender.empty() || sender.front() != ':')
            return false;

        sd_bus_creds *raw = nullptr;

        const uint64_t mask =
                SD_BUS_CREDS_PID |
                SD_BUS_CREDS_EUID |
                SD_BUS_CREDS_PIDFD;

        if (sd_bus_get_name_creds(bus, sender.c_str(), mask, &raw) < 0)
            return false;

        const std::unique_ptr<sd_bus_creds,
                decltype(&sd_bus_creds_unref)> creds(
                        raw, sd_bus_creds_unref);

        pid_t pid = 0;
        uid_t uid = 0;
        int pidfd = -1;

        if (sd_bus_creds_get_pid(creds.get(), &pid) < 0 ||
            sd_bus_creds_get_euid(creds.get(), &uid) < 0 ||
            pid <= 0 || uid != getuid())
            return false;

        if (sd_bus_creds_get_pidfd_dup(creds.get(), &pidfd) < 0)
            return false;

        const bool valid = checkSession(pidfd) && checkExecutable(pid, pidfd);

        close(pidfd);
        return valid;
    }

private:
    static bool checkSession(int pidfd)
    {
        char *raw = nullptr;

        if (sd_pidfd_get_session(pidfd, &raw) < 0)
            return false;

        const std::unique_ptr<char, decltype(&std::free)>
                session(raw, std::free);

        if (!session || !*session)
            return false;

        uid_t uid = 0;

        if (sd_session_get_uid(session.get(), &uid) < 0 ||
            uid != getuid())
            return false;

        if (sd_session_is_active(session.get()) <= 0)
            return false;

        if (sd_session_is_remote(session.get()) != 0)
            return false;

        char *rawType = nullptr;

        if (sd_session_get_type(session.get(), &rawType) < 0)
            return false;

        const std::unique_ptr<char, decltype(&std::free)>
                type(rawType, std::free);

        if (!type || std::string_view(type.get()) != "wayland")
            return false;

        char *rawClass = nullptr;

        if (sd_session_get_class(session.get(), &rawClass) < 0)
            return false;

        const std::unique_ptr<char, decltype(&std::free)>
                sessionClass(rawClass, std::free);

        if (!sessionClass ||
            std::string_view(sessionClass.get()) != "user")
            return false;

        char *rawDesktop = nullptr;

        if (sd_session_get_desktop(session.get(), &rawDesktop) < 0)
            return false;

        const std::unique_ptr<char, decltype(&std::free)>
                desktop(rawDesktop, std::free);

        if (!desktop)
            return false;

        const std::string_view name(desktop.get());

        return name == "Cutefish" || name == "cutefish";
    }

    static bool alive(int fd)
    {
        pollfd descriptor{fd, POLLIN, 0};
        return poll(&descriptor, 1, 0) == 0;
    }

    static bool checkExecutable(pid_t pid, int pidfd)
    {
        if (!alive(pidfd))
            return false;

        struct stat expected{};
        struct stat actual{};

        if (stat(executable, &expected) != 0)
            return false;

        if (!S_ISREG(expected.st_mode) ||
            expected.st_uid != 0 ||
            (expected.st_mode & (S_IWGRP | S_IWOTH)))
            return false;

        const std::string process =
                "/proc/" + std::to_string(pid) + "/exe";

        if (stat(process.c_str(), &actual) != 0)
            return false;

        if (expected.st_dev != actual.st_dev ||
            expected.st_ino != actual.st_ino)
            return false;

        return alive(pidfd);
    }
};

} // namespace cutefish::portal
