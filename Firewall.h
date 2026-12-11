#pragma once

inline constexpr wchar_t SlingFirewallArgument[] = L"/install-firewall";

CString SlingExecutablePath();
HRESULT InstallSlingFirewallRule();
