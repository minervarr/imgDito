#pragma once
#include <string>
#include <vector>

// Asks Android's MediaScanner to index freshly written files so the Gallery shows them.
// `nativeApp` is the android_app* (Host::nativeApp()). A no-op off Android.
void scanMedia(void* nativeApp, const std::vector<std::string>& paths);
