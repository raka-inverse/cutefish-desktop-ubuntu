#include "shortcutregistrationstate.h"

#include <cassert>
#include <iostream>

using Transaction = ShortcutRegistrationState;
using Phase = Transaction::Phase;
using Batch = ShortcutApprovalBatch;

static Batch makeBatch()
{
    Batch batch;

    assert(batch.add({
        "ptt", "Push to Talk", "Ctrl + Space", 57, 2
    }, "v1:57:2:32:pc:Ctrl + Space"));

    assert(batch.add({
        "mute", "Toggle Mute", "Ctrl + Shift + M", 50, 3
    }, "v1:50:3:109:pc:Ctrl + Shift + M"));

    assert(batch.add({
        "deafen", "Toggle Deafen", "Ctrl + Shift + D", 32, 3
    }, "v1:32:3:100:pc:Ctrl + Shift + D"));

    assert(batch.seal());

    return batch;
}

int main()
{
    Transaction transaction;

    assert(transaction.phase() == Phase::Idle);
    assert(!transaction.next());
    assert(!transaction.begin(Batch{}));

    std::cout << "PASS: invalid transaction rejected\n";

    assert(transaction.begin(makeBatch()));
    assert(transaction.phase() == Phase::Registering);

    std::cout << "PASS: registration started\n";

    assert(!transaction.begin(makeBatch()));

    std::cout << "PASS: concurrent transaction rejected\n";

    const auto *first = transaction.next();

    assert(first);
    assert(first->entry.id == "ptt");
    assert(transaction.pending());

    std::cout << "PASS: first shortcut selected\n";

    assert(!transaction.next());

    std::cout << "PASS: concurrent registration rejected\n";

    const auto firstGeneration = transaction.generation();

    assert(transaction.acknowledge(firstGeneration, true));
    assert(transaction.registered() == 1);

    std::cout << "PASS: first registration confirmed\n";

    assert(!transaction.acknowledge(firstGeneration, true));

    std::cout << "PASS: duplicate acknowledgement rejected\n";

    const auto *second = transaction.next();

    assert(second);
    assert(second->entry.id == "mute");

    assert(!transaction.acknowledge(firstGeneration, true));

    std::cout << "PASS: stale acknowledgement rejected\n";

    assert(transaction.acknowledge(
        transaction.generation(), true));

    assert(transaction.registered() == 2);

    std::cout << "PASS: second registration confirmed\n";

    const auto *third = transaction.next();

    assert(third);
    assert(third->entry.id == "deafen");

    assert(transaction.acknowledge(
        transaction.generation(), false));

    assert(transaction.phase() == Phase::RollingBack);
    assert(transaction.registered() == 2);

    std::cout << "PASS: partial failure initiates rollback\n";

    assert(!transaction.next());

    std::cout << "PASS: registration blocked during rollback\n";

    assert(transaction.rollbackFinished(
        transaction.generation()));

    assert(transaction.phase() == Phase::Failed);

    std::cout << "PASS: rollback completed\n";

    assert(!transaction.rollbackFinished(
        transaction.generation()));

    std::cout << "PASS: duplicate rollback rejected\n";

    Transaction success;

    assert(success.begin(makeBatch()));

    for (int i = 0; i < 3; ++i) {
        assert(success.next());

        assert(success.acknowledge(
            success.generation(), true));
    }

    assert(success.phase() == Phase::Committed);
    assert(success.registered() == 3);
    assert(!success.next());

    std::cout << "PASS: complete transaction committed\n";

    Transaction cancelled;

    assert(cancelled.begin(makeBatch()));
    assert(cancelled.next());

    const auto stale = cancelled.generation();

    assert(cancelled.beginRollback());

    assert(!cancelled.acknowledge(stale, true));

    std::cout << "PASS: late response after cancellation rejected\n";

    assert(cancelled.phase() == Phase::RollingBack);

    assert(cancelled.rollbackFinished(
        cancelled.generation()));

    assert(cancelled.phase() == Phase::Failed);

    std::cout << "PASS: pending registration rollback\n";

    assert(success.beginRollback());

    assert(success.phase() == Phase::RollingBack);

    std::cout << "PASS: committed transaction can be revoked\n";

    std::cout << "All registration state tests passed\n";
}
