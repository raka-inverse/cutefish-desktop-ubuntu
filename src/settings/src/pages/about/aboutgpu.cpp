// SPDX-License-Identifier: BSD-3-Clause
#include "pages/about/aboutgpu.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <string_view>

namespace settings::about {
namespace {
namespace fs = std::filesystem;

std::string readLine(const fs::path& path)
{
    std::ifstream file(path);
    std::string line;
    std::getline(file, line);
    return line;
}

std::string pciId(std::string id)
{
    if (id.starts_with("0x") || id.starts_with("0X"))
        id.erase(0, 2);
    if (id.size() != 4 || id.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return {};
    for (char& c : id)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return id;
}

std::string trim(std::string value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return {};
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

std::string combineName(std::string vendor, std::string name)
{
    // pci.ids commonly stores a codename followed by the display name.
    // Prefer a bracketed name when present; preserve the vendor prefix.
    const auto left = name.rfind('[');
    const auto right = name.rfind(']');
    if (left != std::string::npos && right == name.size() - 1 && right > left + 1)
        name = trim(name.substr(left + 1, right - left - 1));
    vendor = trim(vendor);
    for (const std::string_view suffix : {" Corporation", " Inc.", " Inc", " Ltd."}) {
        if (vendor.ends_with(suffix)) {
            vendor.resize(vendor.size() - suffix.size());
            break;
        }
    }
    if (vendor.empty() || name.starts_with(vendor))
        return name;
    return vendor + " " + name;
}

std::string join(const std::set<std::string>& names)
{
    std::string result;
    for (const auto& name : names) {
        if (!result.empty())
            result += ", ";
        result += name;
    }
    return result;
}

std::string databaseName(const fs::path& devicePath, const std::string& vendor, const std::string& device)
{
    for (const char* path : {"/usr/share/misc/pci.ids", "/usr/share/hwdata/pci.ids",
                             "/usr/share/pci.ids", "/usr/share/pciutils/pci.ids"}) {
        std::ifstream file(path);
        if (!file)
            continue;
        auto name = pciGraphicsName(file, vendor, device);
        if (!name.empty())
            return name;
    }

    // udev may have the same PCI descriptions even without a text pci.ids.
    std::error_code ec;
    const auto path = fs::canonical(devicePath, ec);
    if (!ec) {
        std::ifstream udev("/run/udev/data/+pci:" + path.filename().string());
        std::string line, vendorName, modelName;
        while (std::getline(udev, line)) {
            constexpr std::string_view vendorKey = "E:ID_VENDOR_FROM_DATABASE=";
            constexpr std::string_view modelKey = "E:ID_MODEL_FROM_DATABASE=";
            if (line.starts_with(vendorKey))
                vendorName = line.substr(vendorKey.size());
            else if (line.starts_with(modelKey))
                modelName = line.substr(modelKey.size());
        }
        if (!modelName.empty())
            return combineName(vendorName, modelName);
    }
    return "PCI " + vendor + ":" + device;
}
} // namespace

std::string pciGraphicsName(std::istream& database, std::string vendor, std::string device)
{
    vendor = pciId(vendor);
    device = pciId(device);
    if (vendor.empty() || device.empty())
        return {};
    std::string vendorName, line;
    bool matched = false;
    while (std::getline(database, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        if (line[0] != '\t' && line.size() > 4 && (line[4] == ' ' || line[4] == '\t')) {
            const auto id = pciId(line.substr(0, 4));
            if (id.empty())
                continue;
            if (matched)
                break;
            matched = id == vendor;
            if (matched)
                vendorName = trim(line.substr(4));
        } else if (matched && line.size() > 5 && line[0] == '\t' && line[1] != '\t'
                   && (line[5] == ' ' || line[5] == '\t') && pciId(line.substr(1, 4)) == device) {
            const auto name = trim(line.substr(5));
            if (!name.empty())
                return combineName(vendorName, name);
        }
    }
    return {};
}

GraphicsInfo graphicsInfo()
{
    std::set<std::string> models, drivers;
    std::error_code ec;
    for (fs::directory_iterator it("/sys/class/drm", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string card = it->path().filename().string();
        if (!card.starts_with("card") || card.size() <= 4
            || card.find_first_not_of("0123456789", 4) != std::string::npos)
            continue;
        const auto path = it->path() / "device";
        const auto vendor = pciId(readLine(path / "vendor"));
        const auto device = pciId(readLine(path / "device"));
        std::error_code linkError;
        const auto driver = fs::read_symlink(path / "driver", linkError);
        if (!linkError && !driver.filename().empty())
            drivers.insert(driver.filename().string());
        if (!vendor.empty() && !device.empty()) {
            models.insert(databaseName(path, vendor, device));
        } else {
            // Non-PCI GPUs may expose a readable model in sysfs.
            const auto model = trim(readLine(path / "model"));
            if (!model.empty())
                models.insert(model);
        }
    }
    return {join(models), join(drivers)};
}

} // namespace settings::about
