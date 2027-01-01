// PackageCacheDecision.h
//
// Decides which Burn package cache folders and dependency keys are leftovers of DIME.
// This file has no Windows calls, so a console test can run it without an installation.

#pragma once
#include <wchar.h>

namespace DimeCache
{
    enum Kind
    {
        PackageKey,     // Dependencies\{ProductCode}_v<version>
        BundleKey,      // Dependencies\{bundle id}
        PackageFolder,  // Package Cache\{ProductCode}v<version>
        BundleFolder    // Package Cache\{bundle id}
    };

    struct Item
    {
        Kind kind;
        wchar_t name[96];         // key or folder name
        wchar_t id[40];           // "{GUID}": ProductCode or bundle id
        wchar_t version[32];      // from the name of a package item, or the Version value of a bundle key
        wchar_t displayName[128]; // dependency keys only
        wchar_t defaultValue[40]; // dependency keys only
        // Proof read from the computer.
        bool fileIsDime;          // folder: the cached MSI or bundle EXE identifies itself as DIME
        bool usedByDimePackage;   // bundle key: it is a dependent of a DIME package
        bool installed;           // package item: Windows Installer knows this ProductCode
        wchar_t installedVersion[32];
        // Result.
        bool remove;
    };

    struct Session
    {
        const wchar_t* productCode;    // product of this MSI session
        const wchar_t* productVersion;
        const wchar_t* upgradedCodes;  // WIX_UPGRADE_DETECTED: "{a};{b}" or empty
        const wchar_t* burnBundleId;   // the bundle that runs now, or empty
        bool removing;                 // full removal of this product
    };

    inline bool Same(const wchar_t* a, const wchar_t* b)
    {
        for (;; ++a, ++b)
        {
            wchar_t x = *a, y = *b;
            if (x >= L'a' && x <= L'z') x = (wchar_t)(x - 32);
            if (y >= L'a' && y <= L'z') y = (wchar_t)(y - 32);
            if (x != y) return false;
            if (!x) return true;
        }
    }

    inline bool IsGuid(const wchar_t* s, size_t length)
    {
        if (length != 38 || s[0] != L'{' || s[37] != L'}') return false;
        for (int i = 1; i < 37; ++i)
        {
            const wchar_t c = s[i];
            if (i == 9 || i == 14 || i == 19 || i == 24) { if (c != L'-') return false; }
            else if (!((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F'))) return false;
        }
        return true;
    }

    inline bool IsVersion(const wchar_t* s)
    {
        int dots = 0, digits = 0;
        for (; *s; ++s)
        {
            if (*s >= L'0' && *s <= L'9') ++digits;
            else if (*s == L'.' && digits) { ++dots; digits = 0; }
            else return false;
        }
        return digits && dots >= 1 && dots <= 3;
    }

    // Splits "{GUID}", "{GUID}_v1.2.3.4" (keys) or "{GUID}v1.2.3.4" (folders).
    // Returns false for every other name. Such a name is never touched.
    inline bool ParseName(const wchar_t* name, bool folder, Item& item)
    {
        const size_t length = wcslen(name);
        if (length < 38 || length >= 96 || !IsGuid(name, 38)) return false;
        const wchar_t* rest = name + 38;
        const wchar_t* version = L"";
        if (*rest)
        {
            if (!folder && *rest++ != L'_') return false;
            if (*rest++ != L'v' || !IsVersion(rest) || wcslen(rest) >= 32) return false;
            version = rest;
        }
        item.kind = folder ? (*version ? PackageFolder : BundleFolder) : (*version ? PackageKey : BundleKey);
        wcscpy_s(item.name, name);
        wcsncpy_s(item.id, name, 38);
        wcscpy_s(item.version, version);
        return true;
    }

    inline bool ListContains(const wchar_t* list, const wchar_t* id)
    {
        for (; list && *list; ++list)
        {
            if (*list != L'{' || wcslen(list) < 38) continue;
            wchar_t one[39] = {};
            wcsncpy_s(one, list, 38);
            if (Same(one, id)) return true;
        }
        return false;
    }

    // A ProductCode belongs to DIME when this session handles it, or a cached MSI with this code is DIME.
    inline bool IsDimeProduct(const wchar_t* id, const Item* items, int count, const Session& session)
    {
        if (Same(id, session.productCode) || ListContains(session.upgradedCodes, id)) return true;
        for (int i = 0; i < count; ++i)
            if (items[i].kind == PackageFolder && items[i].fileIsDime && Same(items[i].id, id)) return true;
        return false;
    }

    // A package item is still in use when it is the installed version of its product.
    inline bool IsPackageInUse(const Item& item, const Session& session)
    {
        if (Same(item.id, session.productCode))
        {
            if (!Same(item.version, session.productVersion)) return false;
            // After a removal, the bundle that runs the removal deletes its own package.
            return !session.removing || session.burnBundleId[0] != L'\0';
        }
        if (ListContains(session.upgradedCodes, item.id)) return false;
        return item.installed && Same(item.version, item.installedVersion);
    }

    // True when a cached DIME MSI (or this session) has this version.
    inline bool IsDimeVersion(const wchar_t* version, const Item* items, int count, const Session& session)
    {
        if (Same(version, session.productVersion)) return true;
        for (int i = 0; i < count; ++i)
            if (items[i].kind == PackageFolder && items[i].fileIsDime && Same(items[i].version, version)) return true;
        return false;
    }

    inline bool IsDimeBundle(const Item& item, const Item* items, int count, const Session& session)
    {
        if (item.kind == BundleFolder) return item.fileIsDime;
        if (!Same(item.defaultValue, item.id) || wcsncmp(item.displayName, L"DIME", 4) != 0) return false;
        if (item.usedByDimePackage) return true;
        for (int i = 0; i < count; ++i)
            if (items[i].kind == BundleFolder && items[i].fileIsDime && Same(items[i].id, item.id)) return true;
        // Earlier cleanup removed the links of old bundles. The bundle name and version then prove the owner.
        // The 2.0 bundle name is "DIME". The 1.3 bundle name holds the version of its MSI.
        static const wchar_t prefix[] = L"DIME \x8F38\x5165\x6CD5 ";
        const size_t length = sizeof(prefix) / sizeof(wchar_t) - 1;
        const bool dimeName = Same(item.displayName, L"DIME") ||
                              (wcsncmp(item.displayName, prefix, length) == 0 &&
                               Same(item.displayName + length, item.version));
        return dimeName && IsDimeVersion(item.version, items, count, session);
    }

    // Sets "remove" on each leftover. Call this before any item is deleted, because items prove each other.
    inline void Decide(Item* items, int count, const Session& session)
    {
        for (int i = 0; i < count; ++i)
        {
            Item& item = items[i];
            item.remove = false;
            if (item.kind == PackageFolder)
                item.remove = item.fileIsDime && !IsPackageInUse(item, session);
            else if (item.kind == PackageKey)
                item.remove = Same(item.defaultValue, item.id) &&
                              Same(item.displayName, L"DIME \x8F38\x5165\x6CD5") &&
                              IsDimeProduct(item.id, items, count, session) &&
                              !IsPackageInUse(item, session);
            else
                item.remove = !Same(item.id, session.burnBundleId) && IsDimeBundle(item, items, count, session);
        }
    }
}
