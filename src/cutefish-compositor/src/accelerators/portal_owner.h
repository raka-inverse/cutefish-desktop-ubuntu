// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <string>

namespace cutefish::accelerators {

class PortalOwner
{
public:
    static constexpr const char *serviceName =
            "org.freedesktop.impl.portal.desktop.cutefish";

    bool update(const std::string &owner)
    {
        const std::string next =
                !owner.empty() && owner.front() == ':'
                ? owner : std::string{};

        if (next == m_owner)
            return false;

        m_owner = next;
        ++m_generation;
        m_verified = false;
        return true;
    }

    bool verify(const std::string &owner, uint64_t generation)
    {
        if (owner.empty() || owner != m_owner ||
                generation != m_generation)
            return false;

        m_verified = true;
        return true;
    }

    bool accepts(const std::string &sender) const
    {
        return m_verified && !m_owner.empty() &&
               sender == m_owner;
    }

    void revoke()
    {
        m_verified = false;
        ++m_generation;
    }

    const std::string &owner() const
    {
        return m_owner;
    }

    uint64_t generation() const
    {
        return m_generation;
    }

    bool verified() const
    {
        return m_verified;
    }

private:
    std::string m_owner;
    uint64_t m_generation = 0;
    bool m_verified = false;
};

} // namespace cutefish::accelerators
