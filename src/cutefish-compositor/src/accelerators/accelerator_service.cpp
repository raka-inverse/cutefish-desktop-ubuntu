// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE.chromium file.
//
// Upstream: chromium/src/ash/webui/shortcut_customization_ui/backend/
//           accelerator_configuration_provider.cc
// Revision: 8abbac30b9cf2fe976422c58c000c94685648b65

#include "accelerators/accelerator_service.h"
#include "accelerators/portal_shortcut_replacement.h"
#include "accelerators/portal_authorization.h"
#include "accelerators/portal_event_sender.h"
#include "accelerators/portal_shortcut_label.h"
#include "accelerators/portal_shortcut_snapshot.h"
#include "accelerators/portal_key_resolver.h"
#include "accelerators/portal_trigger_parser.h"
#include <chrono>

#include <algorithm>

#include <xkbcommon/xkbcommon.h>

#include "accelerators/accelerator_controller.h"
#include "core/logging.h"
#include "input/dbus_export.h"
#include "input/xkb_tracker.h"

namespace cutefish::accelerators {

namespace {

constexpr auto kService = "org.cutefish.Shortcuts1";
constexpr auto kPath = "/org/cutefish/Shortcuts1";

constexpr size_t kMaxAcceleratorsAllowed = 5;

constexpr uint32_t kCustomizationModifierMask = ShiftDown | ControlDown | AltDown | MetaDown;

// Keys that may not be the activation key of a custom accelerator: power
// control, and the locks whose state xkb owns.
constexpr uint32_t kReservedKeys[] = {
        XKB_KEY_XF86PowerOff, XKB_KEY_XF86Sleep, XKB_KEY_Caps_Lock,
        XKB_KEY_Scroll_Lock,  XKB_KEY_Num_Lock,
};

bool isMetaKeysym(uint32_t keysym)
{
    return keysym == XKB_KEY_Super_L || keysym == XKB_KEY_Super_R;
}

std::string toJsonString(const base::json::Value &object)
{
    return object.serialize();
}

} // namespace

AcceleratorService::AcceleratorService(AcceleratorConfiguration *configuration,
                                       AcceleratorController *controller,
                                       const input::XkbTracker *xkb)
    : m_configuration(configuration)
    , m_controller(controller)
    , m_xkb(xkb)
{
    m_configurationUpdates = m_configuration->acceleratorsUpdated.connect([this] {
        acceleratorsChanged();
        if (m_object)
            m_object->emitSignal("acceleratorsChanged");
    });
}

AcceleratorService::~AcceleratorService() = default;

std::string AcceleratorService::shortcutConvention() const
{
    return m_configuration->convention() == input::ShortcutConvention::Command ? "command" : "pc";
}

void AcceleratorService::dispatchPortalShortcut(
        const PortalShortcutRegistry::Binding &binding,
        bool pressed)
{
    if (!m_object || !m_controller || !m_portalOwner.verified())
        return;

    auto *connection = m_object->connection();

    if (!connection || !connection->bus())
        return;

    if (pressed &&
            (!m_portalRegistrationEnabled ||
             !m_controller->portalShortcutsAllowed()))
        return;

    const auto now = std::chrono::steady_clock::now();

    const auto timestamp = std::chrono::duration_cast<
            std::chrono::milliseconds>(
                    now.time_since_epoch()).count();

    if (!PortalEventSender::send(
                connection->bus(),
                m_portalOwner,
                binding.session,
                binding.id,
                pressed,
                static_cast<uint64_t>(timestamp))) {
        CF_WARNING(cfInput) << "Portal shortcut delivery failed";
    }
}

std::string AcceleratorService::describePortalShortcut(
        uint32_t keycode, uint32_t modifiers,
        std::string &snapshot) const
{
    snapshot.clear();

    if (!m_controller || !m_configuration || !m_xkb)
        return {};

    if (keycode == 0 || keycode > 767 ||
        (modifiers & ~kCustomizationModifierMask) != 0)
        return {};

    const auto accelerator = resolve(keycode, 0, modifiers);

    if (accelerator.keyState() != Accelerator::KeyState::Pressed ||
        accelerator.keysym() == 0 ||
        accelerator.isAltGrDown() ||
        validateAccelerator(accelerator).has_value() ||
        m_controller->hasDesktopShortcut(accelerator))
        return {};

    const auto layoutKeysym = m_xkb->baseKeysym(keycode);

    if (!layoutKeysym || isModifierKeysym(layoutKeysym))
        return {};

    const auto text = keysymText(layoutKeysym);
    const auto key = text.empty()
            ? keysymName(layoutKeysym)
            : text;

    const bool commandMode = shortcutConvention() == "command";

    const auto label = PortalShortcutLabel::format(
            accelerator.modifiers(), key, commandMode);

    snapshot = PortalShortcutSnapshot::create(
            keycode,
            accelerator.modifiers(),
            layoutKeysym,
            commandMode,
            label);

    if (snapshot.empty())
        return {};

    return label;
}

bool AcceleratorService::authorizePortalCaller(
        const std::string &sender)
{
    if (!m_object || !m_controller || sender.empty())
        return false;

    if (sender != m_portalOwner.owner())
        return false;

    const auto generation = m_portalOwner.generation();
    auto *connection = m_object->connection();

    if (!connection || !connection->bus())
        return false;

    if (!PortalAuthorization::verifyIdentity(
                connection->bus(), sender)) {
        if (m_portalOwner.owner() == sender &&
                m_portalOwner.generation() == generation) {
            m_portalOwner.revoke();
            m_controller->portalShortcuts() = PortalShortcutRegistry{};
        }

        return false;
    }

    if (!m_portalOwner.verify(sender, generation))
        return false;

    return m_portalOwner.accepts(sender);
}

bool AcceleratorService::registerService()
{
    if (m_object)
        return true;
    auto exported = input::DBusExport::create(kService, kPath, kService);
    if (!exported) {
        CF_WARNING(cfInput) << "Cannot export the shortcuts service: no session bus";
        return false;
    }
    base::dbus::Object &object = exported->object();
    object.addProperty("shortcutConvention", [this] { return shortcutConvention(); });
    object.addMethod("accelerators", [this] { return accelerators(); });
    object.addMethod("addAccelerator", [this](const std::string &action, uint32_t keycode,
                                              uint32_t keysym, uint32_t modifiers) {
        return addAccelerator(action, keycode, keysym, modifiers);
    }, base::dbus::ArgumentNames{{"action", "keycode", "keysym", "modifiers"}, {"result"}});
    object.addMethod("removeAccelerator",
                     [this](const std::string &action, uint32_t keysym, uint32_t modifiers) {
                         return removeAccelerator(action, keysym, modifiers);
                     },
                     base::dbus::ArgumentNames{{"action", "keysym", "modifiers"}, {"result"}});
    object.addMethod("replaceAccelerator",
                     [this](const std::string &action, uint32_t oldKeysym, uint32_t oldModifiers,
                            uint32_t keycode, uint32_t keysym, uint32_t modifiers) {
                         return replaceAccelerator(action, oldKeysym, oldModifiers, keycode,
                                                   keysym, modifiers);
                     },
                     base::dbus::ArgumentNames{{"action", "oldKeysym", "oldModifiers", "keycode",
                                                "keysym", "modifiers"},
                                               {"result"}});
    object.addMethod("restoreDefault",
                     [this](const std::string &action) { return restoreDefault(action); },
                     base::dbus::ArgumentNames{{"action"}, {"result"}});
    object.addMethod("restoreAllDefaults", [this] { return restoreAllDefaults(); });
    object.addMethod("setCustomCommand",
                     [this](const std::string &action, const std::string &name,
                            const std::string &command) {
                         return setCustomCommand(action, name, command);
                     },
                     base::dbus::ArgumentNames{{"action", "name", "command"}, {"result"}});
    object.addMethod("removeCustomCommand",
                     [this](const std::string &action) { return removeCustomCommand(action); },
                     base::dbus::ArgumentNames{{"action"}, {"result"}});
    object.addMethod("describeKey", [this](uint32_t keycode, uint32_t keysym) {
        return describeKey(keycode, keysym);
    }, base::dbus::ArgumentNames{{"keycode", "keysym"}, {"result"}});
    object.addMethod("preventProcessingAccelerators", "b", "",
                     [this](base::dbus::MethodCall &call) {
                         bool prevent = false;
                         if (!call.read(prevent)) {
                             call.replyError("org.freedesktop.DBus.Error.InvalidArgs",
                                             "Unexpected arguments");
                             return;
                         }
                         const auto sender = call.message().sender();

                         if (sender.empty() || sender.front() != ':') {
                             call.replyError(
                                 "org.freedesktop.DBus.Error.AccessDenied",
                                 "Invalid shortcut recorder owner");
                             return;
                         }

                         if (!m_preventOwner.empty() &&
                             m_preventOwner != sender) {
                             call.replyError(
                                 "org.freedesktop.DBus.Error.AccessDenied",
                                 "Shortcut recording is owned by another client");
                             return;
                         }

                         preventProcessingAccelerators(prevent, sender);
                         call.reply();
                     },
                     base::dbus::ArgumentNames{{"prevent"}, {}});
    object.addMethod("hasCustomAccelerators", [this] { return hasCustomAccelerators(); });
    object.addMethod("performAction",
                     [this](const std::string &action) { return performAction(action); },
                     base::dbus::ArgumentNames{{"action"}, {"result"}});
    object.addMethod("ResolvePortalShortcut", "s", "uuss",
        [this](base::dbus::MethodCall &call) {
            std::string trigger;

            if (!call.read(trigger)) {
                call.replyError(
                    "org.freedesktop.DBus.Error.InvalidArgs",
                    "Invalid portal trigger");
                return;
            }

            if (!authorizePortalCaller(call.message().sender())) {
                call.replyError(
                    "org.freedesktop.DBus.Error.AccessDenied",
                    "Unauthorized portal backend");
                return;
            }

            const auto reject = [&call] {
                call.reply(uint32_t(0), uint32_t(0),
                           std::string{}, std::string{});
            };

            if (!m_xkb || !m_controller ||
                !m_controller->portalShortcutsAllowed()) {
                reject();
                return;
            }

            const auto parsed = PortalTriggerParser::parse(trigger);

            if (!parsed) {
                reject();
                return;
            }

            const auto keycode = PortalKeyResolver::resolve(
                parsed->keysym,
                [this](uint32_t code) {
                    return m_xkb->baseKeysym(code);
                });

            if (!keycode) {
                reject();
                return;
            }

            std::string snapshot;

            const auto label = describePortalShortcut(
                    *keycode, parsed->modifiers, snapshot);

            if (label.empty() || snapshot.empty()) {
                reject();
                return;
            }

            call.reply(*keycode, parsed->modifiers,
                       label, snapshot);
        },
        base::dbus::ArgumentNames{
            {"trigger"},
            {"keycode", "modifiers", "label", "snapshot"}});

    object.addMethod("DescribePortalShortcut", "uu", "ss",
        [this](base::dbus::MethodCall &call) {
            uint32_t keycode = 0;
            uint32_t modifiers = 0;

            if (!call.read(keycode, modifiers)) {
                call.replyError("org.freedesktop.DBus.Error.InvalidArgs",
                                "Invalid shortcut arguments");
                return;
            }

            if (!authorizePortalCaller(call.message().sender())) {
                call.replyError("org.freedesktop.DBus.Error.AccessDenied",
                                "Unauthorized portal backend");
                return;
            }

            if (!m_controller->portalShortcutsAllowed()) {
                call.reply(std::string{}, std::string{});
                return;
            }

            std::string snapshot;
            const auto label = describePortalShortcut(
                    keycode, modifiers, snapshot);

            call.reply(label, snapshot);
        },
        base::dbus::ArgumentNames{
            {"keycode", "modifiers"},
            {"label", "snapshot"}});

    object.addMethod("RegisterPortalShortcut", "ssuus", "b",
        [this](base::dbus::MethodCall &call) {
            std::string session;
            std::string id;
            std::string approvedSnapshot;
            uint32_t keycode = 0;
            uint32_t modifiers = 0;

            if (!call.read(session, id, keycode,
                           modifiers, approvedSnapshot)) {
                call.replyError("org.freedesktop.DBus.Error.InvalidArgs",
                                "Invalid shortcut arguments");
                return;
            }

            if (!authorizePortalCaller(call.message().sender())) {
                call.replyError("org.freedesktop.DBus.Error.AccessDenied",
                                "Unauthorized portal backend");
                return;
            }

            if (!m_portalRegistrationEnabled ||
                !m_controller->portalShortcutsAllowed()) {
                call.reply(false);
                return;
            }

            if (session.empty() || session.size() > 512 ||
                id.empty() || id.size() > 256 ||
                approvedSnapshot.empty() ||
                approvedSnapshot.size() > 256) {
                call.reply(false);
                return;
            }

            std::string currentSnapshot;

            const auto label = describePortalShortcut(
                    keycode, modifiers, currentSnapshot);

            if (label.empty() ||
                !PortalShortcutSnapshot::matches(
                        approvedSnapshot, currentSnapshot)) {
                call.reply(false);
                return;
            }

            auto &registry = m_controller->portalShortcuts();

            const bool added = registry.add({
                session, id, keycode, modifiers
            });

            call.reply(added);
        },
        base::dbus::ArgumentNames{
            {"session", "id", "keycode", "modifiers", "snapshot"},
            {"registered"}});

    object.addMethod("QueryPortalShortcuts", "s", "a(suu)",
        [this](base::dbus::MethodCall &call) {
            if (!authorizePortalCaller(call.message().sender())) {
                call.replyError("org.freedesktop.DBus.Error.AccessDenied",
                                "Unauthorized portal backend");
                return;
            }
            std::string session;
            if (!call.read(session) || session.empty() || session.size() > 512) {
                call.replyError("org.freedesktop.DBus.Error.InvalidArgs", "Invalid session");
                return;
            }
            if (!m_controller || !m_portalRegistrationEnabled) {
                call.replyError("org.freedesktop.DBus.Error.Failed", "Registry unavailable");
                return;
            }
            std::vector<std::tuple<std::string, uint32_t, uint32_t>> rows;
            for (const auto &b : m_controller->portalShortcuts().sessionBindings(session))
                rows.emplace_back(b.id, b.keycode, b.modifiers);
            call.reply(rows);
        }, base::dbus::ArgumentNames{{"session"}, {"bindings"}});

    object.addMethod("ReplacePortalShortcuts", "sa(suuuus)", "b",
        [this](base::dbus::MethodCall &call) {
            if (!authorizePortalCaller(call.message().sender())) {
                call.replyError("org.freedesktop.DBus.Error.AccessDenied",
                                "Unauthorized portal backend");
                return;
            }
            using Replace = PortalShortcutReplacement;
            std::string session;
            Replace::Rows rows;
            if (!call.read(session, rows)) {
                call.replyError("org.freedesktop.DBus.Error.InvalidArgs",
                                "Invalid replacement arguments");
                return;
            }
            if (!m_portalRegistrationEnabled || !m_controller ||
                !m_controller->portalShortcutsAllowed() || !m_portalDeactivated) {
                call.reply(false);
                return;
            }
            Replace::Bindings released;
            const bool committed = Replace::apply(
                m_controller->portalShortcuts(), session, rows,
                [this](uint32_t code, uint32_t mask, const std::string &approved) {
                    std::string current;
                    const auto label = describePortalShortcut(code, mask, current);
                    return !label.empty() && PortalShortcutSnapshot::matches(approved, current);
                }, released);
            if (committed) {
                for (const auto &binding : released)
                    m_portalDeactivated(binding);
            }
            call.reply(committed);
        },
        base::dbus::ArgumentNames{{"session", "replacements"}, {"committed"}});

    object.addMethod("UnregisterPortalShortcut", "ss", "b",
        [this](base::dbus::MethodCall &call) {
            std::string session;
            std::string id;

            if (!call.read(session, id)) {
                call.replyError("org.freedesktop.DBus.Error.InvalidArgs",
                                "Invalid shortcut arguments");
                return;
            }

            if (!authorizePortalCaller(call.message().sender())) {
                call.replyError("org.freedesktop.DBus.Error.AccessDenied",
                                "Unauthorized portal backend");
                return;
            }

            PortalShortcutRegistry::Binding released{};

            const bool removed =
                    m_controller->portalShortcuts().remove(
                        session, id, &released);

            if (!released.id.empty() && m_portalDeactivated)
                m_portalDeactivated(released);

            call.reply(removed);
        },
        base::dbus::ArgumentNames{
            {"session", "id"}, {"removed"}});

    object.addMethod("ClosePortalSession", "s", "",
        [this](base::dbus::MethodCall &call) {
            std::string session;

            if (!call.read(session) || session.empty()) {
                call.replyError("org.freedesktop.DBus.Error.InvalidArgs",
                                "Invalid portal session");
                return;
            }

            if (!authorizePortalCaller(call.message().sender())) {
                call.replyError("org.freedesktop.DBus.Error.AccessDenied",
                                "Unauthorized portal backend");
                return;
            }

            const auto released =
                    m_controller->portalShortcuts().removeSession(session);

            if (m_portalDeactivated) {
                for (const auto &binding : released)
                    m_portalDeactivated(binding);
            }

            call.reply();
        },
        base::dbus::ArgumentNames{{"session"}, {}});

    object.addSignal("acceleratorsChanged", "");
    if (!exported->publish("the shortcuts service"))
        return false;
    m_object = std::move(exported);

    m_portalDeactivated =
            [this](const PortalShortcutRegistry::Binding &binding) {
                dispatchPortalShortcut(binding, false);
            };

    m_portalOwnerWatch = m_object->connection()->watchName(
            PortalOwner::serviceName,
            [this](const std::string &owner) {
                if (!m_portalOwner.update(owner))
                    return;

                // Never transfer bindings to a replacement portal.
                if (m_controller)
                    m_controller->portalShortcuts() = PortalShortcutRegistry{};
            });
    return true;
}

// The members in sorted order, as the service has always sent them.
base::json::Value AcceleratorService::acceleratorToJson(const Accelerator &accelerator,
                                                        AcceleratorActionId id) const
{
    base::json::Value object = base::json::Value::object();
    object.insert("keyName", keysymName(accelerator.keysym()));
    object.insert("keyState",
                  accelerator.keyState() == Accelerator::KeyState::Pressed ? "pressed"
                                                                           : "released");
    object.insert("keyText", keysymText(accelerator.keysym()));
    object.insert("keysym", int64_t(accelerator.keysym()));
    object.insert("modifiers", int64_t(accelerator.modifiers()));
    const auto defaultId = m_configuration->idForDefaultAccelerator(accelerator);
    object.insert("type", defaultId && toActionId(*defaultId) == id ? "default" : "user");
    return object;
}

std::string AcceleratorService::accelerators()
{
    base::json::Value::Array actions;
    for (const auto &[id, accelerators] : m_configuration->acceleratorMapping()) {
        // Free custom slots are not actions yet.
        const auto custom = m_configuration->customCommand(id);
        if (isCustomCommand(id) && !custom)
            continue;
        base::json::Value::Array current;
        for (const Accelerator &accelerator : accelerators)
            current.push_back(acceleratorToJson(accelerator, id));
        base::json::Value::Array defaults;
        for (const Accelerator &accelerator : m_configuration->defaultAcceleratorsForId(id))
            defaults.push_back(acceleratorToJson(accelerator, id));
        base::json::Value entry = base::json::Value::object();
        entry.insert("accelerators", std::move(current));
        entry.insert("defaults", std::move(defaults));
        entry.insert("name", acceleratorActionName(static_cast<AcceleratorAction>(id)));
        if (custom) {
            base::json::Value object = base::json::Value::object();
            object.insert("command", custom->command);
            object.insert("name", custom->name);
            entry.insert("custom", std::move(object));
        }
        actions.push_back(std::move(entry));
    }
    base::json::Value root = base::json::Value::object();
    root.insert("actions", std::move(actions));
    return toJsonString(root);
}

Accelerator AcceleratorService::resolve(uint32_t keycode, uint32_t keysym, uint32_t modifiers) const
{
    // The compositor's keymap is what the client typed against, so the evdev
    // code gives the same base keysym the filter will see.
    uint32_t resolved = keycode != 0 && m_xkb ? m_xkb->baseKeysym(keycode) : 0;
    if (resolved == 0)
        resolved = xkb_keysym_to_lower(keysym);
    // On a positional layout a punctuation key is stored as the US key at its
    // position, which is what the filter will look it up by.
    if (m_configuration->usesPositionalLookup() && keycode != 0) {
        if (const uint32_t positional = positionalUsKeysym(keycode, resolved))
            resolved = positional;
    }
    // A lone Meta triggers on release, so Meta+<key> can still be typed with Meta held.
    const uint32_t customizationModifiers = modifiers & kCustomizationModifierMask;
    const bool metaTap = isMetaKeysym(resolved) && customizationModifiers == NoModifier;
    return Accelerator(resolved, keycode, customizationModifiers,
                       metaTap ? Accelerator::KeyState::Released : Accelerator::KeyState::Pressed);
}

std::optional<AcceleratorConfigResult>
AcceleratorService::validateAction(const std::string &name, AcceleratorActionId *id) const
{
    const auto action = acceleratorActionFromName(name);
    if (!action || !m_configuration->isValid(toActionId(*action)))
        return AcceleratorConfigResult::NotFound;
    *id = toActionId(*action);
    return std::nullopt;
}

std::optional<AcceleratorConfigResult>
AcceleratorService::validateAccelerator(const Accelerator &accelerator) const
{
    const uint32_t modifiers = accelerator.modifiers() & kCustomizationModifierMask;

    if (accelerator.keyState() == Accelerator::KeyState::Released)
        return std::nullopt;

    if (modifiers == NoModifier && !isFunctionKeysym(accelerator.keysym()))
        return AcceleratorConfigResult::MissingModifier;

    if (std::find(std::begin(kReservedKeys), std::end(kReservedKeys), accelerator.keysym())
        != std::end(kReservedKeys)) {
        return AcceleratorConfigResult::ReservedKeyNotAllowed;
    }

    if (isModifierKeysym(accelerator.keysym()) || accelerator.keysym() == 0)
        return AcceleratorConfigResult::KeyNotAllowed;

    if (modifiers == ShiftDown)
        return AcceleratorConfigResult::ShiftOnlyNotAllowed;

    return std::nullopt;
}

std::optional<base::json::Value>
AcceleratorService::preprocessAddAccelerator(AcceleratorActionId id, const Accelerator &accelerator)
{
    const AcceleratorAction *found = m_configuration->findAcceleratorAction(accelerator);
    if (!found)
        return std::nullopt;

    const std::string conflictName = acceleratorActionName(*found);

    if (toActionId(*found) == id) {
        m_pending.reset();
        base::json::Value object = base::json::Value::object();
        object.insert("conflictAction", conflictName);
        object.insert("result", toString(AcceleratorConfigResult::Conflict));
        return object;
    }

    // Taking a combination from another action needs a second, identical
    // request as confirmation.
    if (!m_pending || m_pending->action != id || m_pending->accelerator != accelerator) {
        m_pending = PendingAccelerator {accelerator, id};
        m_conflictState = ConflictErrorState::AwaitingConflictResolution;
        base::json::Value object = base::json::Value::object();
        object.insert("conflictAction", conflictName);
        object.insert("result", toString(AcceleratorConfigResult::ConflictCanOverride));
        return object;
    }
    if (m_conflictState == ConflictErrorState::AwaitingConflictResolution)
        m_conflictState = ConflictErrorState::Standby;
    return std::nullopt;
}

AcceleratorService::ConflictErrorState
AcceleratorService::maybeHandleNonMetaAccelerator(const Accelerator &accelerator,
                                                  AcceleratorActionId id)
{
    const std::vector<Accelerator> defaults = m_configuration->defaultAcceleratorsForId(id);
    if (std::find(defaults.begin(), defaults.end(), accelerator) != defaults.end())
        return ConflictErrorState::Standby;
    // Custom command shortcuts are keys the user picked on purpose: no second
    // press to confirm them.
    if (isCustomCommand(id)) {
        m_pending.reset();
        return ConflictErrorState::Standby;
    }

    if (m_conflictState != ConflictErrorState::AwaitingNonMetaConfirmation)
        m_pending.reset();

    // Applications never see Meta. Under the Command convention they get both
    // Command and Control as Ctrl, so only the two together are clear of them.
    const bool clear = m_configuration->convention() == input::ShortcutConvention::Command
            ? accelerator.isMetaDown() && accelerator.isControlDown()
            : accelerator.isMetaDown();
    if (!clear && !isFunctionKeysym(accelerator.keysym())
        && accelerator.keyState() == Accelerator::KeyState::Pressed) {
        if (!m_pending || m_pending->action != id || m_pending->accelerator != accelerator) {
            m_pending = PendingAccelerator {accelerator, id};
            return ConflictErrorState::AwaitingNonMetaConfirmation;
        }
    }
    return ConflictErrorState::Standby;
}

std::string AcceleratorService::result(AcceleratorConfigResult result,
                                       const std::string &conflictAction) const
{
    base::json::Value object = base::json::Value::object();
    if (!conflictAction.empty())
        object.insert("conflictAction", conflictAction);
    object.insert("result", toString(result));
    return toJsonString(object);
}

std::string AcceleratorService::addAccelerator(const std::string &action, uint32_t keycode,
                                               uint32_t keysym, uint32_t modifiers)
{
    AcceleratorActionId id = 0;
    if (const auto error = validateAction(action, &id))
        return result(*error);
    const Accelerator accelerator = resolve(keycode, keysym, modifiers);

    const std::vector<Accelerator> defaults = m_configuration->defaultAcceleratorsForId(id);
    if (std::find(defaults.begin(), defaults.end(), accelerator) == defaults.end()) {
        if (const auto error = validateAccelerator(accelerator)) {
            m_pending.reset();
            return result(*error);
        }
    }

    if (const auto current = m_configuration->acceleratorsForAction(id);
        current && current->size() >= kMaxAcceleratorsAllowed) {
        return result(AcceleratorConfigResult::MaximumAcceleratorsReached);
    }

    if (const auto conflict = preprocessAddAccelerator(id, accelerator))
        return toJsonString(*conflict);

    m_conflictState = maybeHandleNonMetaAccelerator(accelerator, id);
    if (m_conflictState != ConflictErrorState::Standby)
        return result(AcceleratorConfigResult::NonMetaAcceleratorWarning);

    m_pending.reset();
    return result(m_configuration->addUserAccelerator(id, accelerator));
}

std::string AcceleratorService::removeAccelerator(const std::string &action, uint32_t keysym,
                                                  uint32_t modifiers)
{
    AcceleratorActionId id = 0;
    if (const auto error = validateAction(action, &id))
        return result(*error);
    Accelerator accelerator = resolve(0, keysym, modifiers);
    // A default that triggers on release is one the caller does not know
    // about: it only ever sees presses.
    if (!m_configuration->findAcceleratorAction(accelerator)) {
        accelerator.setKeyState(Accelerator::KeyState::Released);
        if (!m_configuration->findAcceleratorAction(accelerator))
            accelerator.setKeyState(Accelerator::KeyState::Pressed);
    }
    return result(m_configuration->removeAccelerator(id, accelerator));
}

std::string AcceleratorService::replaceAccelerator(const std::string &action, uint32_t oldKeysym,
                                                   uint32_t oldModifiers, uint32_t keycode,
                                                   uint32_t keysym, uint32_t modifiers)
{
    AcceleratorActionId id = 0;
    if (const auto error = validateAction(action, &id))
        return result(*error);
    Accelerator oldAccelerator = resolve(0, oldKeysym, oldModifiers);
    if (!m_configuration->findAcceleratorAction(oldAccelerator)) {
        oldAccelerator.setKeyState(Accelerator::KeyState::Released);
        if (!m_configuration->findAcceleratorAction(oldAccelerator))
            oldAccelerator.setKeyState(Accelerator::KeyState::Pressed);
    }
    const Accelerator newAccelerator = resolve(keycode, keysym, modifiers);

    const std::vector<Accelerator> defaults = m_configuration->defaultAcceleratorsForId(id);
    if (std::find(defaults.begin(), defaults.end(), newAccelerator) == defaults.end()) {
        if (const auto error = validateAccelerator(newAccelerator))
            return result(*error);
    }

    const AcceleratorAction *oldId = m_configuration->findAcceleratorAction(oldAccelerator);
    if (!oldId || toActionId(*oldId) != id)
        return result(AcceleratorConfigResult::NotFound);

    if (const auto conflict = preprocessAddAccelerator(id, newAccelerator))
        return toJsonString(*conflict);

    m_conflictState = maybeHandleNonMetaAccelerator(newAccelerator, id);
    if (m_conflictState != ConflictErrorState::Standby)
        return result(AcceleratorConfigResult::NonMetaAcceleratorWarning);

    m_pending.reset();
    return result(m_configuration->replaceAccelerator(id, oldAccelerator, newAccelerator));
}

std::string AcceleratorService::restoreDefault(const std::string &action)
{
    AcceleratorActionId id = 0;
    if (const auto error = validateAction(action, &id))
        return result(*error);
    return result(m_configuration->restoreDefault(id));
}

std::string AcceleratorService::setCustomCommand(const std::string &action, const std::string &name,
                                                 const std::string &command)
{
    base::json::Value object = base::json::Value::object();
    std::optional<AcceleratorActionId> id;
    if (!action.empty()) {
        const auto found = acceleratorActionFromName(action);
        if (!found || !isCustomCommand(*found)) {
            object.insert("result", toString(AcceleratorConfigResult::NotFound));
            return toJsonString(object);
        }
        id = toActionId(*found);
    }
    if (command.find_first_not_of(" \t\n") == std::string::npos) {
        object.insert("result", "invalid-command");
        return toJsonString(object);
    }
    const auto slot = m_configuration->setCustomCommand(id, name.empty() ? command : name, command);
    if (!slot) {
        object.insert("result", "no-free-slot");
        return toJsonString(object);
    }
    object.insert("action", acceleratorActionName(static_cast<AcceleratorAction>(*slot)));
    object.insert("result", toString(AcceleratorConfigResult::Success));
    return toJsonString(object);
}

std::string AcceleratorService::removeCustomCommand(const std::string &action)
{
    const auto found = acceleratorActionFromName(action);
    if (!found || !isCustomCommand(*found)
        || !m_configuration->removeCustomCommand(toActionId(*found)))
        return result(AcceleratorConfigResult::NotFound);
    return result(AcceleratorConfigResult::Success);
}

std::string AcceleratorService::restoreAllDefaults()
{
    return result(m_configuration->restoreAllDefaults());
}

std::string AcceleratorService::describeKey(uint32_t keycode, uint32_t keysym)
{
    const Accelerator accelerator = resolve(keycode, keysym, NoModifier);
    base::json::Value object = base::json::Value::object();
    object.insert("keyName", keysymName(accelerator.keysym()));
    object.insert("keyText", keysymText(accelerator.keysym()));
    object.insert("keysym", int64_t(accelerator.keysym()));
    object.insert("modifierKey", isModifierKeysym(accelerator.keysym()));
    return toJsonString(object);
}

void AcceleratorService::preventProcessingAccelerators(bool prevent)
{
    preventProcessingAccelerators(prevent, {});
}

void AcceleratorService::preventProcessingAccelerators(bool prevent, const std::string &owner)
{
    // The pending state resets whenever the recorder starts or stops.
    m_pending.reset();
    m_conflictState = ConflictErrorState::Standby;
    m_controller->setPreventProcessingAccelerators(prevent);
    setPreventOwner(prevent ? owner : std::string());
}

void AcceleratorService::setPreventOwner(const std::string &owner)
{
    if (owner == m_preventOwner)
        return;
    m_preventOwnerWatch = {};
    m_preventOwner = owner;
    if (owner.empty() || !m_object)
        return;
    // Also reports a caller that left before the watch was in place.
    m_preventOwnerWatch = m_object->connection()->watchName(
            owner, [this, owner](const std::string &current) {
                if (current.empty())
                    releasePreventOwner(owner);
            });
}

void AcceleratorService::releasePreventOwner(const std::string &owner)
{
    if (owner != m_preventOwner)
        return;
    preventProcessingAccelerators(false);
}

bool AcceleratorService::hasCustomAccelerators()
{
    return m_configuration->hasCustomAccelerators();
}

bool AcceleratorService::performAction(const std::string &action)
{
    const auto id = acceleratorActionFromName(action);
    return id && m_controller->performActionWithoutKey(*id);
}

} // namespace cutefish::accelerators
