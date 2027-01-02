#pragma once
#include "Globals.h"
#if defined(DIME_RUST_STORE) || defined(DIME_BACKUP)
#include "rust/include/lime_version.h"
#endif

namespace LimeCore
{
// The lime-core headers and the library must have the same version. Ask this before the first call of the library.
// A build without lime-core has no library to compare.
inline bool usable()
{
#if defined(DIME_RUST_STORE) || defined(DIME_BACKUP)
    static const bool same = [] {
        const int32_t version = lime_core_version();
        if (version != LIME_CORE_VERSION)
            debugPrint(L"lime-core is not used: the library is %d, the headers are %d", version, int(LIME_CORE_VERSION));
        return version == LIME_CORE_VERSION;
    }();
    return same;
#else
    return true;
#endif
}

// The preselect setting for composing. 智慧選字 (2) needs lime-core. The saved setting does not change.
inline int preselect(int mode) { return mode == 2 && !usable() ? 0 : mode; }
}
