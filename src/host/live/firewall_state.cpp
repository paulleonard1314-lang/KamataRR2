#include "host/live/firewall_state.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <netfw.h>
#include <oleauto.h>

#include <array>
#endif

namespace kamata::host::live {

#ifdef _WIN32
bool firewallShuts(std::uint16_t udpPort) {
  std::array<wchar_t, 1024> path{};
  const DWORD length = ::GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
  if (length == 0 || length >= path.size()) return false;
  const HRESULT begun = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  bool shut = false;
  INetFwMgr* firewall = nullptr;
  if (SUCCEEDED(::CoCreateInstance(__uuidof(NetFwMgr), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwMgr), reinterpret_cast<void**>(&firewall))) && firewall != nullptr) {
    const BSTR program = ::SysAllocString(path.data());
    VARIANT allowed, restricted;
    ::VariantInit(&allowed);
    ::VariantInit(&restricted);
    if (program != nullptr && SUCCEEDED(firewall->IsPortAllowed(program, NET_FW_IP_VERSION_V4, udpPort, nullptr, NET_FW_IP_PROTOCOL_UDP, &allowed, &restricted)))
      shut = allowed.vt == VT_BOOL && allowed.boolVal == VARIANT_FALSE;
    ::VariantClear(&allowed);
    ::VariantClear(&restricted);
    ::SysFreeString(program);
    firewall->Release();
  }
  if (SUCCEEDED(begun)) ::CoUninitialize();
  return shut;
}
#else
bool firewallShuts(std::uint16_t) { return false; }
#endif

}  // namespace kamata::host::live
