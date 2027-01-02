// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "core/common.h"
#include <memory>
#include <functional>
#include <string>
namespace cutefish::ui { class Window; }
namespace fm {
enum class OptionsPage { Settings, View, Toolbar };
std::unique_ptr<ui::Window> browserOptions(ui::Window* parent, OptionsPage page, const std::string& url,
                                           std::function<void()> close);
}
