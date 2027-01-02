// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <iosfwd>
#include <string>

namespace settings::about {

struct GraphicsInfo {
    std::string model;
    std::string driver;
};

// The PCI database is local and optional. IDs are four hexadecimal digits.
std::string pciGraphicsName(std::istream& database, std::string vendor, std::string device);
GraphicsInfo graphicsInfo();

} // namespace settings::about
