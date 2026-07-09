#pragma once

#include <string>

namespace wss {

bool EnsureTrustedDefaultStateDir(const std::wstring& dir, std::wstring& report);

}
