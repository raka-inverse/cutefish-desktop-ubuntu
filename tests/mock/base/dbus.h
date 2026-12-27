#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace cutefish::base::dbus {

class Message
{
public:
    std::string source = ":1.42";

    const std::string &sender() const
    {
        return source;
    }

    void append(const std::string &) {}
};

class Reply
{
public:
    bool error = false;
    uint32_t resultCode = 50;
    uint32_t resultModifiers = 3;
    std::string resultLabel = "Ctrl + Shift + M";
    std::string resultSnapshot = "v1:50:3:109:pc:Ctrl + Shift + M";
    Message msg;

    bool isError() const
    {
        return error;
    }

    const Message &message() const
    {
        return msg;
    }

    bool read(uint32_t &code,
              uint32_t &modifiers,
              std::string &label,
              std::string &snapshot) const
    {
        code = resultCode;
        modifiers = resultModifiers;
        label = resultLabel;
        snapshot = resultSnapshot;
        return true;
    }
};

class PendingCall
{
public:
    bool valid = false;

    bool isNull() const
    {
        return !valid;
    }

    void reset()
    {
        valid = false;
    }
};

class Connection
{
public:
    using Callback = std::function<void(const Reply &)>;

    bool failImmediately = false;
    Callback pending;

    Message newMethodCall(
            const std::string &,
            const std::string &,
            const std::string &,
            const std::string &)
    {
        return {};
    }

    PendingCall callAsync(
            const Message &,
            Callback callback,
            std::chrono::microseconds)
    {
        if (failImmediately) {
            Reply reply;
            reply.error = true;
            callback(reply);
            return {};
        }

        pending = std::move(callback);
        return PendingCall{true};
    }
};

} // namespace cutefish::base::dbus
