// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutrecordinginterface.h"

#include "base/event_loop.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <type_traits>

using Interface = ShortcutRecordingInterface;
using Runtime = ShortcutRecordingRuntime;
using Native = NativeShortcutRecording;

static_assert(std::is_abstract_v<Interface>);

static_assert(
    std::has_virtual_destructor_v<Interface>);

static_assert(
    std::is_base_of_v<Interface, Native>);

static_assert(
    !std::is_copy_constructible_v<Runtime>);

static_assert(
    !std::is_copy_assignable_v<Runtime>);

int main()
{
    cutefish::base::EventLoop loop;

    Runtime runtime;

    std::cout
        << "PASS: dedicated recording runtime created"
        << std::endl;

    int callbacks = 0;

    {
        std::shared_ptr<Interface> recording =
            std::make_shared<Native>(runtime);

        assert(!recording->start(
            "", [&](bool) {
                ++callbacks;
            }));

        assert(!recording->start(
            "org.cutefish.Shortcuts1",
            [&](bool) {
                ++callbacks;
            }));

        assert(!recording->start(
            ":1.42", {}));

        assert(callbacks == 0);

        std::cout
            << "PASS: invalid acquisition rejected"
            << std::endl;

        assert(!recording->stop(
            [&](bool) {
                ++callbacks;
            }));

        assert(callbacks == 0);

        std::cout
            << "PASS: release without acquisition rejected"
            << std::endl;

        recording->cancel();
        recording->cancel();

        assert(callbacks == 0);

        std::cout
            << "PASS: repeated cancellation"
            << std::endl;
    }

    assert(callbacks == 0);

    std::cout
        << "PASS: interface destruction"
        << std::endl;

    for (int i = 0; i < 10000; ++i) {
        std::unique_ptr<Interface> recording =
            std::make_unique<Native>(runtime);

        recording->cancel();
    }

    assert(callbacks == 0);

    std::cout
        << "PASS: 10000 interface lifecycles"
        << std::endl;

    std::cout
        << "ALL RECORDING INTERFACE TESTS PASSED"
        << std::endl;

    return 0;
}
