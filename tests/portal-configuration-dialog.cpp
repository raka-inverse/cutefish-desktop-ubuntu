#include "shortcutconfigurationdialog.h"

#include "ui/application.h"

#include <fontconfig/fontconfig.h>

#include <cassert>
#include <iostream>
#include <memory>
#include <type_traits>

using Dialog = ShortcutConfigurationDialog;

static_assert(!std::is_copy_constructible_v<Dialog>);
static_assert(!std::is_copy_assignable_v<Dialog>);

static int runTest(int argc, char **argv)
{
    cutefish::ui::Application application(
        argc, argv,
        cutefish::ui::Application::Platform::Headless);

    auto *loop = &application.loop();

    {
        auto dialog = std::make_shared<Dialog>(
            nullptr, loop);

        assert(!dialog->active());
        assert(!dialog->busy());

        std::cout << "PASS: initial dialog state\n";

        dialog->cancel();
        dialog->cancel();

        assert(!dialog->active());

        std::cout << "PASS: repeated cancellation\n";

        const bool opened = dialog->show(
            "",
            "Test Application",
            {{"mute", "Toggle Mute", std::nullopt}},
            [] { return true; },
            [] {},
            [](auto) {
                assert(false);
            });

        assert(!opened);

        std::cout << "PASS: invalid owner rejected\n";
    }

    {
        auto dialog = std::make_shared<Dialog>(
            nullptr, loop);

        assert(!dialog->show(
            ":1.42",
            "",
            {{"mute", "Toggle Mute", std::nullopt}},
            [] { return true; },
            [] {},
            [](auto) {
                assert(false);
            }));

        std::cout << "PASS: empty application name rejected\n";
    }

    {
        auto dialog = std::make_shared<Dialog>(
            nullptr, loop);

        assert(!dialog->show(
            ":1.42",
            "Invalid\nApplication",
            {{"mute", "Toggle Mute", std::nullopt}},
            [] { return true; },
            [] {},
            [](auto) {
                assert(false);
            }));

        std::cout << "PASS: invalid application name rejected\n";
    }

    {
        auto dialog = std::make_shared<Dialog>(
            nullptr, loop);

        assert(!dialog->show(
            ":1.42",
            "Test Application",
            {},
            [] { return true; },
            [] {},
            [](auto) {
                assert(false);
            }));

        std::cout << "PASS: empty request rejected\n";
    }

    {
        auto dialog = std::make_shared<Dialog>(
            nullptr, loop);

        assert(!dialog->show(
            ":1.42",
            "Test Application",
            {{"mute", "Toggle Mute", std::nullopt}},
            {},
            [] {},
            [](auto) {
                assert(false);
            }));

        std::cout << "PASS: missing recording handler rejected\n";
    }

    {
        Dialog unmanaged(nullptr, loop);

        assert(!unmanaged.show(
            ":1.42",
            "Test Application",
            {{"mute", "Toggle Mute", std::nullopt}},
            [] { return true; },
            [] {},
            [](auto) {
                assert(false);
            }));

        std::cout << "PASS: unmanaged dialog rejected\n";
    }

    for (int i = 0; i < 10000; ++i) {
        auto dialog = std::make_shared<Dialog>(
            nullptr, loop);

        dialog->cancel();
    }

    std::cout << "PASS: 10000 dialog lifecycle cycles\n";

    std::cout << "ALL DIALOG LIFECYCLE TESTS PASSED\n";

    return 0;
}

int main(int argc, char **argv)
{
    const int result = runTest(argc, argv);

    FcFini();

    std::cout << "PASS: Fontconfig cleanup completed"
              << std::endl;

    return result;
}
