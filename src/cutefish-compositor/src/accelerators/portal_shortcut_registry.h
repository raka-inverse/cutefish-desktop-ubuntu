// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace cutefish::accelerators {

class PortalShortcutRegistry
{
public:
    struct Binding {
        std::string session;
        std::string id;
        uint32_t keycode;
        uint32_t modifiers;
    };

    using Key = std::pair<uint32_t, uint32_t>;

    bool add(const Binding &binding)
    {
        if (binding.session.empty() || binding.id.empty() || !binding.keycode)
            return false;

        const Key key{binding.keycode, binding.modifiers};

        if (m_bindings.contains(key))
            return false;

        for (const auto &[_, existing] : m_bindings) {
            if (existing.session == binding.session &&
                existing.id == binding.id)
                return false;
        }

        return m_bindings.emplace(key, binding).second;
    }

    const Binding *press(uint32_t keycode, uint32_t modifiers)
    {
        if (m_active.contains(keycode))
            return nullptr;

        const auto it = m_bindings.find({keycode, modifiers});
        if (it == m_bindings.end())
            return nullptr;

        const auto result = m_active.emplace(keycode, it->second);
        return &result.first->second;
    }

    bool release(uint32_t keycode, Binding &binding)
    {
        const auto it = m_active.find(keycode);
        if (it == m_active.end())
            return false;

        binding = it->second;
        m_active.erase(it);
        return true;
    }

    bool isActive(uint32_t keycode) const
    {
        return m_active.contains(keycode);
    }

    bool remove(const std::string &session,
                const std::string &id,
                Binding *released = nullptr)
    {
        if (released)
            *released = Binding{};

        for (auto it = m_bindings.begin();
                it != m_bindings.end(); ++it) {
            const auto &binding = it->second;

            if (binding.session != session || binding.id != id)
                continue;

            const auto active = m_active.find(binding.keycode);

            if (active != m_active.end() &&
                active->second.session == session &&
                active->second.id == id) {
                if (released)
                    *released = active->second;

                m_active.erase(active);
            }

            m_bindings.erase(it);
            return true;
        }

        return false;
    }

    std::vector<Binding> sessionBindings(const std::string &session) const
    {
        std::vector<Binding> result;
        for (const auto &item : m_bindings)
            if (item.second.session == session)
                result.push_back(item.second);
        return result;
    }

    // Caller checks permissions, desktop conflicts and snapshots first.
    // Compare and commit on the compositor thread without dispatching callbacks.
    bool replaceSession(const std::string &session,
                        const std::vector<Binding> &expected,
                        const std::vector<Binding> &replacement,
                        std::vector<Binding> &released)
    {
        if (session.empty() || session.size() > 512 || expected.empty() ||
            expected.size() > 8 || expected.size() != replacement.size())
            return false;

        std::map<std::string, Key> oldKeys;
        auto staged = m_bindings;
        for (auto it = staged.begin(); it != staged.end();) {
            if (it->second.session != session) {
                ++it;
                continue;
            }
            oldKeys.emplace(it->second.id, it->first);
            it = staged.erase(it);
        }
        if (oldKeys.size() != expected.size())
            return false;

        for (const auto &b : expected) {
            auto it = oldKeys.find(b.id);
            if (b.session != session || it == oldKeys.end() ||
                it->second != Key{b.keycode, b.modifiers})
                return false;
            oldKeys.erase(it);
        }

        std::map<std::string, Key> newKeys;
        for (const auto &b : replacement) {
            const Key key{b.keycode, b.modifiers};
            if (b.session != session || b.id.empty() || b.id.size() > 256 ||
                !b.keycode || b.keycode > 767 || (b.modifiers & ~uint32_t(15)) ||
                !newKeys.emplace(b.id, key).second || !staged.emplace(key, b).second)
                return false;
        }
        for (const auto &b : expected)
            if (!newKeys.contains(b.id))
                return false;

        std::vector<Binding> changed;
        for (const auto &[code, b] : m_active) {
            if (b.session == session && newKeys.at(b.id) != Key{code, b.modifiers})
                changed.push_back(b);
        }
        m_bindings.swap(staged);
        for (const auto &b : changed)
            m_active.erase(b.keycode);
        released.swap(changed);
        return true;
    }

    std::vector<Binding> removeSession(const std::string &session)
    {
        std::vector<Binding> released;

        for (auto it = m_active.begin(); it != m_active.end();) {
            if (it->second.session == session) {
                released.push_back(it->second);
                it = m_active.erase(it);
            } else {
                ++it;
            }
        }

        std::erase_if(m_bindings, [&](const auto &entry) {
            return entry.second.session == session;
        });

        return released;
    }

    std::vector<Binding> releaseAll()
    {
        std::vector<Binding> released;

        for (const auto &[_, binding] : m_active)
            released.push_back(binding);

        m_active.clear();
        return released;
    }

private:
    std::map<Key, Binding> m_bindings;
    std::map<uint32_t, Binding> m_active;
};

} // namespace cutefish::accelerators
