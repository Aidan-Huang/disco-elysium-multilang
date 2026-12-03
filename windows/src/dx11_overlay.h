#pragma once

#include <string>

namespace disco {

// Starts the background DX11 hook installer thread. Call once after DLL attach.
void StartOverlaySystem();

// Cleanly tears down hooks on DLL unload (best effort).
void StopOverlaySystem();

} // namespace disco
