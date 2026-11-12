// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Marshal native menu access from bmw::Looper to the app's IHmiProcUnit coroutine executor.
#ifndef ENTRY_AAD_HMIAPP_HOME_DISPATCH_HPP
#define ENTRY_AAD_HMIAPP_HOME_DISPATCH_HPP
namespace evo {
namespace app {
bool onOwnedNativeThread();
bool nativeOwnedHomeUpdate(bool wanted, bool probing, bool connected);
void nativeOwnedHomeClose();
bool nativeOwnedHomeActive();
}  // namespace app
}  // namespace evo
#endif
