#include "pch.h"
#include "Firewall.h"
#include <atlbase.h>
#include <netfw.h>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

CString SlingExecutablePath()
{
	constexpr DWORD capacity = 32768;
	CString path;
	DWORD length = ::GetModuleFileNameW(nullptr, path.GetBuffer(capacity), capacity);
	path.ReleaseBuffer(length < capacity ? length : 0);
	return path;
}

namespace
{
	HRESULT EnsureAppRule(INetFwRules& rules, const CString& executable)
	{
		CComBSTR name(CString(L"Sling LAN - ") + executable);
		CComPtr<INetFwRule> rule;
		HRESULT result = rules.Item(name, &rule);
		if (SUCCEEDED(result))
		{
			CComBSTR program, remote;
			VARIANT_BOOL enabled = VARIANT_FALSE;
			NET_FW_RULE_DIRECTION direction{};
			NET_FW_ACTION action{};
			long profiles = 0, protocol = 0;
			if (FAILED(result = rule->get_ApplicationName(&program)) ||
			    FAILED(result = rule->get_RemoteAddresses(&remote)) ||
			    FAILED(result = rule->get_Enabled(&enabled)) ||
			    FAILED(result = rule->get_Direction(&direction)) ||
			    FAILED(result = rule->get_Action(&action)) ||
			    FAILED(result = rule->get_Profiles(&profiles)) ||
			    FAILED(result = rule->get_Protocol(&protocol))) return result;

			if (program && remote && _wcsicmp(program, executable) == 0 &&
			    _wcsicmp(remote, L"LocalSubnet") == 0 && enabled == VARIANT_TRUE &&
			    direction == NET_FW_RULE_DIR_IN && action == NET_FW_ACTION_ALLOW &&
			    profiles == NET_FW_PROFILE2_PRIVATE && protocol == NET_FW_IP_PROTOCOL_ANY)
				return S_OK;

			// An administrator may have intentionally changed a rule with this name.
			return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
		}
		if (result != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) return result;

		result = rule.CoCreateInstance(__uuidof(NetFwRule));
		if (FAILED(result)) return result;
		if (FAILED(result = rule->put_Name(name)) ||
		    FAILED(result = rule->put_ApplicationName(CComBSTR(executable))) ||
		    FAILED(result = rule->put_Protocol(NET_FW_IP_PROTOCOL_ANY)) ||
		    FAILED(result = rule->put_RemoteAddresses(CComBSTR(L"LocalSubnet"))) ||
		    FAILED(result = rule->put_Profiles(NET_FW_PROFILE2_PRIVATE)) ||
		    FAILED(result = rule->put_Direction(NET_FW_RULE_DIR_IN)) ||
		    FAILED(result = rule->put_Action(NET_FW_ACTION_ALLOW)) ||
		    FAILED(result = rule->put_Enabled(VARIANT_TRUE))) return result;
		return rules.Add(rule);
	}

	HRESULT InstallRule(const CString& executable)
	{
		CComPtr<INetFwPolicy2> policy;
		HRESULT result = policy.CoCreateInstance(__uuidof(NetFwPolicy2));
		if (FAILED(result)) return result;

		long profiles = 0;
		result = policy->get_CurrentProfileTypes(&profiles);
		if (FAILED(result)) return result;
		const bool privateActive = (profiles & NET_FW_PROFILE2_PRIVATE) != 0;
		if (privateActive)
		{
			NET_FW_MODIFY_STATE state{};
			result = policy->get_LocalPolicyModifyState(&state);
			if (FAILED(result)) return result;
			if (state != NET_FW_MODIFY_STATE_OK)
				return HRESULT_FROM_WIN32(ERROR_ACCESS_DISABLED_BY_POLICY);
		}

		CComPtr<INetFwRules> rules;
		result = policy->get_Rules(&rules);
		if (FAILED(result)) return result;
		result = EnsureAppRule(*rules, executable);
		if (FAILED(result)) return result;
		return privateActive ? S_OK : S_FALSE;
	}
}

HRESULT InstallSlingFirewallRule()
{
	CString executable = SlingExecutablePath();
	if (executable.IsEmpty()) return HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME);
	HRESULT result = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	if (FAILED(result)) return result;
	result = InstallRule(executable);
	::CoUninitialize();
	return result;
}
