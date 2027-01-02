// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "globalshortcutssession.h"
#include "shortcutregistrationclient.h"

class ShortcutReplacementTransaction
{
public:
    using Client = ShortcutRegistrationClient;
    using Session = GlobalShortcutsSession;
    using Batch = ShortcutApprovalBatch;
    using Outcome = Session::Outcome;
    using Lookup = std::function<Session *()>;
    using Done = std::function<void(Outcome)>;

    // The portal owns the client until completion or session teardown.
    // Lookup resolves the original frontend and path without retaining a session pointer.
    static bool start(Client &client, const std::string &owner,
                      Session::Ticket ticket, Batch after, Lookup lookup, Done done)
    {
        if (!lookup || !done || client.busy() || !ticket)
            return false;
        auto *s = lookup();
        if (!s || !s->editing(ticket) || !Client::validDestination(owner, s->path()))
            return false;
        const auto path = s->path();
        const auto before = s->bindings();
        if (!s->stageEdit(ticket, after))
            return false;

        auto current = [lookup, path, ticket]() -> Session * {
            auto *live = lookup();
            return live && live->path() == path && live->editing(ticket) &&
                   live->replacing() ? live : nullptr;
        };
        auto finish = [current, ticket, done](Outcome result) {
            auto *live = current();
            if (live && live->finishEdit(ticket, result))
                done(result);
        };
        const bool sent = client.replaceShortcuts(owner, path, before, after,
            [&client, owner, path, before, after, current, finish](Client::Replacement r) {
                if (!current())
                    return;
                if (r == Client::Replacement::Committed)
                    return finish(Outcome::Commit);
                if (r == Client::Replacement::Rejected)
                    return finish(Outcome::Keep);
                // Never retry a write whose outcome is unknown.
                if (!client.queryReplacement(owner, path, before, after,
                        [finish](Client::Observed result) {
                            using O = Client::Observed;
                            finish(result == O::After ? Outcome::Commit :
                                   result == O::Before ? Outcome::Keep : Outcome::Unresolved);
                        }))
                    finish(Outcome::Unresolved);
            });
        if (!sent)
            s->finishEdit(ticket, Outcome::Keep);
        return sent;
    }
};
