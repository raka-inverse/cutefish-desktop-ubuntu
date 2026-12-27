#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>

namespace cutefish::base::dbus {

struct Variant {
    std::string text;

    Variant() = default;

    explicit Variant(const std::string &value)
        : text(value)
    {
    }
};

using VariantMap = std::map<std::string, Variant>;

struct Message {
    std::string source = ":1.18";
    std::string destination;
    std::string method;
    std::string token;
    std::string kind;
    std::string appId;
    std::string parent;
    VariantMap options;

    const std::string &sender() const
    {
        return source;
    }

    void append(const std::string &value)
    {
        token = value;
    }

    void append(const std::string &requestToken,
                const std::string &requestKind,
                const std::string &application,
                const std::string &parentWindow,
                const VariantMap &properties)
    {
        token = requestToken;
        kind = requestKind;
        appId = application;
        parent = parentWindow;
        options = properties;
    }
};

struct Reply {
    bool error = false;
    bool readable = true;
    uint32_t response = 0;
    Message msg;

    bool isError() const
    {
        return error;
    }

    const Message &message() const
    {
        return msg;
    }

    bool read(uint32_t &value, VariantMap &) const
    {
        if (!readable)
            return false;

        value = response;
        return true;
    }
};

struct PendingCall {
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
    bool authorized = true;

    int prompts = 0;
    int dismissals = 0;

    Message lastPrompt;
    Message lastDismiss;

    Callback pending;

    Connection *bus()
    {
        return this;
    }

    Message newMethodCall(
            const std::string &owner,
            const std::string &,
            const std::string &,
            const std::string &method)
    {
        Message message;
        message.destination = owner;
        message.method = method;
        return message;
    }

    PendingCall callAsync(
            const Message &message,
            Callback callback,
            std::chrono::microseconds)
    {
        if (failImmediately) {
            Reply reply;
            reply.error = true;
            callback(reply);
            return {};
        }

        ++prompts;
        lastPrompt = message;
        pending = std::move(callback);

        return PendingCall{true};
    }

    bool send(const Message &message)
    {
        if (message.method == "Dismiss") {
            ++dismissals;
            lastDismiss = message;
        }

        return true;
    }
};

} // namespace cutefish::base::dbus
