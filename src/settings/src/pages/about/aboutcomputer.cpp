#include "widgets/rcdevice.h"
// SPDX-License-Identifier: BSD-3-Clause

#include "pages/about/aboutcomputer.h"

#include <fstream>
#include <string>
#include <vector>

#include "base/dbus.h"
#include "base/i18n.h"
#include "base/process.h"
#include "pages/about/aboutinfo.h"
#include "pages/about/aboutgpu.h"
#include "ui/application.h"
#include "ui/cell_layout.h"
#include "ui/dialog_window.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/window.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "widgets/sections.h"

using namespace cutefish;
using namespace cutefish::ui;
using cutefish::i18n::tr;

namespace settings {
namespace {

constexpr auto kService = "org.cutefish.AboutComputer";
constexpr auto kPath = "/AboutComputer";

// Read only the installed metapackage record; no package command or network
// activity, and no guessed version when the port package is unavailable.
std::string portVersion()
{
    std::ifstream file("/var/lib/dpkg/status");
    std::string line;
    std::string version;
    bool isPort = false;
    bool installed = false;
    while (std::getline(file, line)) {
        if (line.empty()) {
            if (isPort && installed)
                return version;
            isPort = installed = false;
            version.clear();
        } else if (line.starts_with("Package: ")) {
            isPort = line == "Package: cutefish-desktop-ubuntu";
        } else if (line.starts_with("Version: ")) {
            version = line.substr(9);
        } else if (line.starts_with("Status: ")) {
            installed = line == "Status: install ok installed";
        }
    }
    return isPort && installed ? version : std::string();
}

} // namespace

int runAboutComputer(Application& application)
{
    // The summary is independent of the Settings window. A repeated click
    // focuses the same summary instead of launching extra Settings instances.
    base::dbus::Connection* bus = application.sessionBus();
    if (bus && !bus->requestName(kService)) {
        base::dbus::Proxy existing(bus, kService, kPath, kService);
        existing.call("activate", application.takeActivationToken());
        return 0;
    }

    DialogWindow dialog(nullptr, tr("About Computer"), 458);
    ColumnLayout* content = dialog.setContent<ColumnLayout>();
    content->setSpacing(metrics::m);
    auto *device=content->addChild<DeviceStrip>();
    device->setLayoutHints({.fillWidth=true});
    device->devices={DeviceStrip::chassis()};
    const auto model=about::computerModel();
    Label* title = content->addChild<Label>(model.empty()?"Cutefish":model);
    title->setWrap(true);
    title->setFontSize(metrics::points(22));
    title->setWeight(700);
    title->setLayoutHints({.horizontalAlignment = Alignment::Center});
    SecondaryLabel* system = content->addChild<SecondaryLabel>(about::prettyProductName());
    system->setWrap(true);
    system->setLayoutHints({.horizontalAlignment=Alignment::Center});

    Card* card = content->addChild<Card>(Card::Style::List);
    const auto addInfo = [card](const std::string& name, std::string value) {
        if (!value.empty())
            card->addChild<InfoRow>(name, std::move(value));
    };

    addInfo(tr("Processor"), about::processor());
    addInfo(tr("RAM"), about::memorySize());
    const auto graphics = about::graphicsInfo();
    addInfo(tr("Graphics"), graphics.model.empty() ? tr("Unknown") : graphics.model);


    addInfo(tr("Internal storage"), about::internalStorage());
    addInfo(tr("Cutefish port version"), portVersion());

    SecondaryLabel* error = content->addChild<SecondaryLabel>(tr("Could not open Settings."));
    error->setWrap(true);
    error->setVisible(false);
    RowLayout* buttons = content->addChild<RowLayout>();
    buttons->setSpacing(metrics::s);
    buttons->setLayoutHints({.horizontalAlignment = Alignment::Center});
    DialogButton* close = buttons->addChild<DialogButton>(tr("Close"));
    DialogButton* details = buttons->addChild<DialogButton>(tr("More Info…"), true);
    close->onClicked = [&dialog] { dialog.close(); };
    details->onClicked = [&dialog, details, error] {
        if (!dialog.window())
            return;
        details->setEnabled(false);
        error->setVisible(false);
        dialog.window()->requestActivationToken([&dialog, details, error](const std::string& token) {
            if (!dialog.window())
                return;
            const std::vector<std::string> env = token.empty()
                ? std::vector<std::string>{}
                : std::vector<std::string>{"XDG_ACTIVATION_TOKEN=" + token};
            if (base::Process::startDetached("cutefish-settings", {"-m", "about"}, {}, env) > 0) {
                dialog.close();
            } else {
                details->setEnabled(true);
                error->setVisible(true);
            }
        });
    };
    dialog.onClosed = [&application] { application.quit(); };
    dialog.window()->addShortcut(NoModifier, key::Escape, [&dialog] { dialog.close(); });
    base::dbus::Object object(bus, kPath, kService);
    object.addMethod("activate", [&dialog](const std::string& token) {
        if (dialog.window())
            dialog.window()->activate(token);
    });
    if (bus)
        object.publish();
    dialog.show();
    return application.run();
}
} // namespace settings
