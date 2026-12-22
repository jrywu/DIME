// Backup.cpp — 備份與還原：使用者檔案的清單、結果和畫面文字。

#include "framework.h"
#include "Backup.h"

#ifdef DIME_BACKUP
#include <shlobj.h>
#include "../BuildInfo.h"
#include "SuppliedTables.h"

#define BACKUP_WIDE2(text) L##text
#define BACKUP_WIDE(text) BACKUP_WIDE2(text)

namespace Backup
{
namespace
{
// 備份檔以 role 辨識檔案。發行後不能變更 role。
struct File { const wchar_t* role; const wchar_t* name; const wchar_t* label; };

const File SETTINGS[] = {
    { L"dayi-settings",     L"DayiConfig.ini",    L"大易輸入法設定" },
    { L"array-settings",    L"ArrayConfig.ini",   L"行列輸入法設定" },
    { L"phonetic-settings", L"PhoneConfig.ini",   L"注音輸入法設定" },
    { L"generic-settings",  L"GenericConfig.ini", L"自建輸入法設定" },
};

const File TABLES[] = {
    { L"dayi-main",             L"Dayi.cin",            L"大易主碼表" },
    { L"array-main",            L"Array.cin",           L"行列主碼表" },
    { L"array-special",         L"Array-special.cin",   L"行列特別碼碼表" },
    { L"array-shortcode",       L"Array-shortcode.cin", L"行列簡碼碼表" },
    { L"array-ext-b",           L"Array-Ext-B.cin",     L"行列 Unicode Ext. B 碼表" },
    { L"array-ext-cd",          L"Array-Ext-CD.cin",    L"行列 Unicode Ext. CD 碼表" },
    { L"array-ext-ef",          L"Array-Ext-EF.cin",    L"行列 Unicode Ext. E-J 碼表" },
    { L"array-40",              L"Array40.cin",         L"行列40碼表" },
    { L"array-phrase",          L"Array-Phrase.cin",    L"行列詞庫碼表" },
    { L"phonetic-main",         L"Phone.cin",           L"注音主碼表" },
    { L"generic-main",          L"Generic.cin",         L"自建主碼表" },
    { L"related-phrases",       L"Phrase.cin",          L"聯想詞彙表" },
    { L"dayi-custom",           L"DAYI-CUSTOM.txt",     L"大易自建詞庫" },
    { L"dayi-custom-table",     L"DAYI-CUSTOM.cin",     L"大易自建詞庫（碼表）" },
    { L"array-custom",          L"ARRAY-CUSTOM.txt",    L"行列自建詞庫" },
    { L"array-custom-table",    L"ARRAY-CUSTOM.cin",    L"行列自建詞庫（碼表）" },
    { L"phonetic-custom",       L"PHONETIC-CUSTOM.txt", L"注音自建詞庫" },
    { L"phonetic-custom-table", L"PHONETIC-CUSTOM.cin", L"注音自建詞庫（碼表）" },
    { L"generic-custom",        L"GENERIC-CUSTOM.txt",  L"自建輸入法的自建詞庫" },
    { L"generic-custom-table",  L"GENERIC-CUSTOM.cin",  L"自建輸入法的自建詞庫（碼表）" },
    { L"simplified-chinese",    L"TCSC.cin",            L"繁簡轉換表" },
    { L"character-frequency",   L"TCFreq.cin",          L"字頻表" },
};

const wchar_t SETTINGS_FOLDER[] = L"preferences/windows/";
const wchar_t TABLES_FOLDER[] = L"tables/";

LimeStore::Text view(const std::wstring& text) { return { text.data(), text.size() }; }
std::wstring copy(LimeStore::Text text) { return text.size ? std::wstring(text.data, text.size) : std::wstring(); }

std::wstring folder(int id)
{
    WCHAR path[MAX_PATH] = {};
    if (!SHGetSpecialFolderPathW(nullptr, path, id, TRUE)) return {};
    return std::wstring(path) + L"\\DIME\\";
}

std::wstring installedFolder()
{
    WCHAR path[MAX_PATH] = {};
    if (!GetEnvironmentVariableW(L"ProgramW6432", path, MAX_PATH))
        GetEnvironmentVariableW(L"ProgramFiles", path, MAX_PATH);
    return std::wstring(path) + L"\\DIME\\";
}

std::wstring fullPath(const std::wstring& file)
{
    const DWORD size = GetFullPathNameW(file.c_str(), 0, nullptr, nullptr);
    if (!size) return file;
    std::wstring path(size, L'\0');
    path.resize(GetFullPathNameW(file.c_str(), size, &path[0], nullptr));
    return path;
}

// 使用者的檔案位置。view 的內容在這個物件存在時有效。
class Profile
{
public:
    Profile()
        : data(folder(CSIDL_LOCAL_APPDATA)), roaming(folder(CSIDL_APPDATA)), installed(installedFolder()),
          database(data + L"lime.db"), legacy(data + L"Phrase.db"), seed(installed + L"lime.db"),
          safety(data)
    {
        texts.reserve(3 * (_countof(SETTINGS) + _countof(TABLES)));
        for (const auto& file : SETTINGS) add(Part::Settings, SETTINGS_FOLDER, file);
        for (const auto& file : TABLES) add(Part::Table, TABLES_FOLDER, file);
        for (const auto* hash : SUPPLIED_TABLES) supplied.push_back({ hash, wcslen(hash) });
        value.database = view(database);
        value.legacy = view(legacy);
        value.seed = view(seed);
        value.safety = view(safety);
        value.installed = view(installed);
        value.product = view(product);
        value.version = view(version);
        value.files = files.data();
        value.fileCount = files.size();
        value.supplied = supplied.data();
        value.suppliedCount = supplied.size();
    }
    // 找不到使用者資料夾時，不能用相對路徑代替。
    bool valid() const { return !data.empty() && !roaming.empty(); }

    LimeStore::Profile value{};

private:
    void add(Part part, const wchar_t* prefix, const File& file)
    {
        texts.push_back(file.role);
        const auto role = view(texts.back());
        texts.push_back(std::wstring(prefix) + file.name);
        const auto name = view(texts.back());
        texts.push_back(roaming + file.name);
        files.push_back({ part, role, name, view(texts.back()) });
    }

    std::wstring data, roaming, installed, database, legacy, seed, safety;
    std::wstring product = L"DIME", version = BACKUP_WIDE(BUILD_VERSION_STR_SHORT);
    std::vector<std::wstring> texts;
    std::vector<LimeStore::ProfileFile> files;
    std::vector<LimeStore::Text> supplied;
};

void record(void* context, Part part, Status status, LimeStore::Text name, LimeStore::Text detail)
{
    try { static_cast<Entries*>(context)->push_back({ part, status, copy(name), copy(detail) }); }
    catch (...) {} // 例外不能通過 Rust 函式。
}

size_t count(const Entries& entries, Part part, Status status)
{
    size_t result = 0;
    for (const auto& entry : entries) result += entry.part == part && entry.status == status;
    return result;
}

std::wstring list(const Entries& entries, Part part, Status status)
{
    std::wstring text;
    for (const auto& entry : entries)
        if (entry.part == part && entry.status == status)
            text += L"\n　" + label(entry) + (entry.detail.empty() ? L"" : L"：" + entry.detail);
    return text;
}
}

Code create(const std::wstring& file, Entries& entries)
{
    const Profile profile;
    if (!profile.valid()) return Code::Io;
    return LimeStore::lime_backup_create(&profile.value, view(fullPath(file)), record, &entries);
}

Code Package::open(const std::wstring& file, Entries& entries)
{
    const Profile profile;
    if (!profile.valid()) return Code::Io;
    LimeStore::lime_restore_close(handle);
    Code code = Code::Internal;
    handle = LimeStore::lime_restore_open(&profile.value, view(fullPath(file)), record, &entries, &code);
    return code;
}

Code Package::apply(Entries& entries)
{
    return handle ? LimeStore::lime_restore_apply(handle, record, &entries) : Code::Internal;
}

std::wstring errorText(Code code)
{
    switch (code)
    {
    case Code::Ok:           return L"完成。";
    case Code::Busy:         return L"另一個備份、還原或碼表匯入正在執行。請稍後再試一次。";
    case Code::NoDatabase:   return L"找不到個人詞庫。請先使用 DIME 輸入文字，再備份。";
    case Code::DiskFull:     return L"磁碟空間不足。請清出空間後再試一次。";
    case Code::NotBackup:    return L"這個檔案不是 DIME 的完整備份。";
    case Code::Damaged:      return L"備份檔的內容已損壞。";
    case Code::Newer:        return L"較新版本的 DIME 建立了這個備份檔。請先更新 DIME。";
    case Code::Unsafe:       return L"備份檔含有不安全的內容，DIME 不會還原。";
    case Code::TooLarge:     return L"備份檔的內容超過大小上限，DIME 不會還原。";
    case Code::OtherSchema:  return L"備份檔的資料庫不屬於 DIME，無法還原。";
    case Code::DatabaseBusy: return L"應用程式正在使用個人詞庫。請關閉正在輸入文字的應用程式，再試一次。";
    case Code::LivePath:     return L"DIME 使用這個檔案或資料夾。請選擇其他位置。";
    case Code::Upgrade:      return L"DIME 無法更新備份檔的舊版資料庫。請重新安裝 DIME 後再試一次。";
    case Code::LiveDatabase: return L"目前的個人詞庫已損壞或格式不正確，因此無法備份。您可以從先前的備份檔還原。";
    case Code::Sqlite:       return L"讀取或寫入個人詞庫時發生錯誤。";
    case Code::Io:           return L"無法讀取或寫入檔案。請檢查檔案位置和存取權限。";
    default:                 return L"發生內部錯誤。";
    }
}

std::wstring label(const Entry& entry)
{
    if (entry.part == Part::Database) return L"個人詞庫";
    for (const auto& file : SETTINGS)
        if (entry.name == std::wstring(SETTINGS_FOLDER) + file.name) return file.label;
    for (const auto& file : TABLES)
        if (entry.name == std::wstring(TABLES_FOLDER) + file.name) return file.label;
    return entry.name;
}

std::wstring createdText(const Entries& entries)
{
    for (const auto& entry : entries)
    {
        if (entry.part != Part::Package || entry.status != Status::Done) continue;
        SYSTEMTIME utc = {}, local = {};
        if (swscanf_s(entry.name.c_str(), L"%4hu-%2hu-%2huT%2hu:%2hu", &utc.wYear, &utc.wMonth, &utc.wDay,
                      &utc.wHour, &utc.wMinute) != 5 || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
            return entry.name;
        WCHAR text[32] = {};
        swprintf_s(text, L"%04u-%02u-%02u %02u:%02u", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute);
        return text;
    }
    return {};
}

std::wstring confirmText(const Entries& entries)
{
    std::wstring version;
    for (const auto& entry : entries)
        if (entry.part == Part::Package && entry.status == Status::Done) version = entry.detail;
    std::wstring text = L"備份時間：" + createdText(entries) + L"\n備份版本：" + version +
        L"\n\n備份檔的內容：\n　個人詞庫（含學習紀錄）" +
        list(entries, Part::Settings, Status::Done) + list(entries, Part::Table, Status::Done);
    if (count(entries, Part::Package, Status::Ignored))
        text += L"\n\n這個版本不認得下列項目，不會還原：" + list(entries, Part::Package, Status::Ignored);
    return text + L"\n\n還原會取代目前的個人詞庫和上列項目。DIME 會先自動備份目前的資料。\n\n確定要還原嗎？";
}

std::wstring resultText(const Entries& entries)
{
    auto summary = [&](Part part, const wchar_t* unit) {
        const auto done = count(entries, part, Status::Done), failed = count(entries, part, Status::Failed);
        if (!done && !failed) return std::wstring(L"備份檔沒有這類資料");
        std::wstring text = L"已還原 " + std::to_wstring(done) + unit;
        if (failed) text += L"，" + std::to_wstring(failed) + unit + L"失敗";
        return text;
    };
    std::wstring text = L"個人詞庫：";
    text += count(entries, Part::Database, Status::Done) ? L"已還原" : L"未還原";
    text += L"\n碼表：" + summary(Part::Table, L" 個檔案");
    text += L"\n設定：" + summary(Part::Settings, L" 個檔案");
    if (!complete(entries))
        text += L"\n\n無法還原下列檔案。請依原因處理後，再還原一次。若檔案正在使用中，請先關閉使用它的應用程式。" +
            list(entries, Part::Table, Status::Failed) + list(entries, Part::Settings, Status::Failed);
    if (count(entries, Part::Table, Status::Kept))
        text += L"\n\n備份檔沒有下列碼表，因此保留目前的碼表：" + list(entries, Part::Table, Status::Kept);
    return text + safetyText(entries, true);
}

std::wstring safetyText(const Entries& entries, bool restored)
{
    for (const auto& entry : entries)
        if (entry.part == Part::Safety && entry.status == Status::Done && !restored)
            return L"\n\n這次還原前建立的備份：\n" + entry.name;
        else if (entry.part == Part::Safety && entry.status == Status::Done)
            return L"\n\n還原前的資料已備份到：\n" + entry.name + (entry.detail.empty()
                ? L"\n若要回復還原前的資料，請還原這個檔案。DIME 只保留最近 5 份自動備份。"
                : L"\n還原前的個人詞庫已損壞或格式不正確，因此 DIME 不能還原這份備份。它只供救援資料使用。");
    return {};
}

bool complete(const Entries& entries)
{
    return !count(entries, Part::Table, Status::Failed) && !count(entries, Part::Settings, Status::Failed);
}
}
#endif
