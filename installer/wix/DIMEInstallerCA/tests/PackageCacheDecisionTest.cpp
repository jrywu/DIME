// Console test of PackageCacheDecision.h. It reads no registry and no files.
// Run: scripts/test_installer_cache_decision.ps1

#include <stdio.h>
#include "../PackageCacheDecision.h"

using namespace DimeCache;

#define OLD  L"{11111111-1111-1111-1111-111111111111}"
#define NOW  L"{22222222-2222-2222-2222-222222222222}"
#define OTH  L"{33333333-3333-3333-3333-333333333333}"
#define B1   L"{AAAAAAAA-1111-1111-1111-111111111111}"
#define B2   L"{BBBBBBBB-2222-2222-2222-222222222222}"
#define NAME L"DIME \x8F38\x5165\x6CD5"

static Item items[32];
static int count = 0;
static int failures = 0;

static int Add(const wchar_t* name, bool folder, const wchar_t* display = L"", const wchar_t* version = nullptr)
{
    Item& item = items[count];
    item = {};
    if (!ParseName(name, folder, item)) { wprintf(L"FAIL parse %s\n", name); ++failures; }
    wcscpy_s(item.displayName, display);
    wcscpy_s(item.defaultValue, item.id);
    if (version) wcscpy_s(item.version, version);
    return count++;
}

static void Expect(const char* what, int index, bool remove)
{
    if (items[index].remove == remove) return;
    printf("FAIL %s: expected %s\n", what, remove ? "remove" : "keep");
    ++failures;
}

int main()
{
    Item scratch = {};
    const wchar_t* rejected[] = { L"", L"PkgNsisUninstall", L"{11111111}", OLD L"x", OLD L"v", OLD L"v1..2", OLD L"v1.2\\.." };
    for (const wchar_t* name : rejected)
        if (ParseName(name, true, scratch)) { wprintf(L"FAIL accepted %s\n", name); ++failures; }

    // Upgrade from 1.0.0.1 to 1.0.0.2 by bundle B2. B1 is the old bundle.
    const int oldFolder = Add(OLD L"v1.0.0.1", true);          items[oldFolder].fileIsDime = true;
    const int oldKey = Add(OLD L"_v1.0.0.1", false, NAME);
    const int newFolder = Add(NOW L"v1.0.0.2", true);          items[newFolder].fileIsDime = true;
    const int newKey = Add(NOW L"_v1.0.0.2", false, NAME);
    const int oldBundle = Add(B1, false, NAME L" 1.0.0.1", L"1.0.0.1");
    const int newBundle = Add(B2, false, NAME L" 1.0.0.2", L"1.0.0.2");
    const int newBundleFolder = Add(B2, true);                  items[newBundleFolder].fileIsDime = true;
    // Items of other programs.
    const int otherFolder = Add(OTH L"v5.0", true);
    const int otherKey = Add(OTH L"_v5.0", false, L"Other");
    const int sameName = Add(OTH L"_v6.0", false, NAME);        // name only: no proof
    const int otherBundle = Add(OTH, false, L"Other 1.0.0.1", L"1.0.0.1");
    const int otherBundleFolder = Add(OTH, true);
    // An old DIME bundle whose MSI is gone, without any proof.
    const int unproven = Add(L"{CCCCCCCC-3333-3333-3333-333333333333}", false, NAME L" 0.9.0.0", L"0.9.0.0");

    Session upgrade = { NOW, L"1.0.0.2", OLD, B2, false };
    Decide(items, count, upgrade);
    Expect("old cached MSI", oldFolder, true);
    Expect("old package key", oldKey, true);
    Expect("old bundle key", oldBundle, true);
    Expect("current cached MSI", newFolder, false);
    Expect("current package key", newKey, false);
    Expect("running bundle key", newBundle, false);
    Expect("running bundle folder", newBundleFolder, false);
    Expect("other folder", otherFolder, false);
    Expect("other key", otherKey, false);
    Expect("same name without proof", sameName, false);
    Expect("other bundle key", otherBundle, false);
    Expect("other bundle folder", otherBundleFolder, false);
    Expect("unproven old bundle", unproven, false);

    // Removal through the bundle: Burn owns the current items.
    Session burnRemoval = { NOW, L"1.0.0.2", L"", B2, true };
    Decide(items, count, burnRemoval);
    Expect("burn removal: current MSI", newFolder, false);
    Expect("burn removal: current key", newKey, false);
    Expect("burn removal: running bundle", newBundle, false);
    Expect("burn removal: old MSI", oldFolder, true);

    // Removal through the MSI entry: nothing of DIME stays.
    Session msiRemoval = { NOW, L"1.0.0.2", L"", L"", true };
    Decide(items, count, msiRemoval);
    Expect("MSI removal: current MSI", newFolder, true);
    Expect("MSI removal: current key", newKey, true);
    Expect("MSI removal: bundle key", newBundle, true);
    Expect("MSI removal: bundle folder", newBundleFolder, true);
    Expect("MSI removal: other key", otherKey, false);

    // Another installed DIME product (the other architecture or a newer line) keeps its items.
    items[oldFolder].installed = items[oldKey].installed = true;
    wcscpy_s(items[oldFolder].installedVersion, L"1.0.0.1");
    wcscpy_s(items[oldKey].installedVersion, L"1.0.0.1");
    Decide(items, count, msiRemoval);
    Expect("installed product MSI", oldFolder, false);
    Expect("installed product key", oldKey, false);

    // A bundle that a DIME package lists as a dependent is proved.
    items[unproven].usedByDimePackage = true;
    Decide(items, count, msiRemoval);
    Expect("linked bundle", unproven, true);

    // DIME 2.0 names. The bundle name is "DIME" and has no version. The package name has no nightly label.
    count = 0;
    const int folder13 = Add(OLD L"v1.3.864.26365", true);      items[folder13].fileIsDime = true;
    const int key13 = Add(OLD L"_v1.3.864.26365", false, NAME);
    const int bundle13 = Add(B1, false, NAME L" 1.3.864.26365", L"1.3.864.26365");
    const int folder20 = Add(NOW L"v2.0.1138.26365", true);     items[folder20].fileIsDime = true;
    const int key20 = Add(NOW L"_v2.0.1138.26365", false, NAME);
    const int bundle20 = Add(B2, false, L"DIME", L"2.0.1138.26365");
    const int noProof20 = Add(L"{CCCCCCCC-3333-3333-3333-333333333333}", false, L"DIME", L"2.0.900.26300");
    const int longerName = Add(OTH, false, L"DIME Tools", L"2.0.1138.26365");

    // Upgrade from 1.3 to 2.0 by a new 2.0 bundle.
    const wchar_t* next = L"{44444444-4444-4444-4444-444444444444}";
    Session to20 = { next, L"2.0.1200.27001", OLD, L"{DDDDDDDD-4444-4444-4444-444444444444}", false };
    Decide(items, count, to20);
    Expect("1.3 cached MSI", folder13, true);
    Expect("1.3 package key", key13, true);
    Expect("1.3 bundle key", bundle13, true);
    Expect("2.0 cached MSI", folder20, true);
    Expect("2.0 package key", key20, true);
    Expect("2.0 bundle key", bundle20, true);
    Expect("2.0 bundle key without proof", noProof20, false);
    Expect("other name that starts with DIME", longerName, false);

    // Removal of 2.0 through the MSI entry. The cached MSI is gone, and the session proves the version.
    count = 0;
    const int lone20 = Add(B2, false, L"DIME", L"2.0.1138.26365");
    Session remove20 = { NOW, L"2.0.1138.26365", L"", L"", true };
    Decide(items, count, remove20);
    Expect("MSI removal: 2.0 bundle key", lone20, true);

    printf(failures ? "%d failure(s)\n" : "PASS\n", failures);
    return failures ? 1 : 0;
}
