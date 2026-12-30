#pragma once
#include <cstdlib>
namespace t3k::config
{
    /// Publishable key: identifies the app, is not a secret.
    inline constexpr const char* publishableKey = "t3k_pub_QgmlMw1OWF60elFupYVT3CmwRiyhqely";
   #if DW_TEST
    inline const char* apiOrigin = std::getenv ("DW_T3K_ORIGIN") ? std::getenv ("DW_T3K_ORIGIN") : "http://127.0.0.1:1";
   #else
    inline constexpr const char* apiOrigin = "https://www.tone3000.com";
   #endif
    inline constexpr int demoArchitecture = 2;
}
