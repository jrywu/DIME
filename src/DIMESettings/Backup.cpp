// Backup.cpp — 備份、合併與還原：使用者檔案的清單、結果和畫面文字。

#include "framework.h"
#include "Backup.h"

#ifdef DIME_BACKUP
#include <shlobj.h>
#include "../PrivateDatabase.h"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <sstream>
#include <thread>
#include "../BuildInfo.h"
#include "SuppliedTables.h"
#include "InputTableNames.h"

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
    { L"cangjie-settings",  L"CangjieConfig.ini", L"倉頡輸入法設定" },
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
    { L"cangjie-main",          L"Cangjie.cin",         L"倉頡主碼表" },
    { L"related-phrases",       L"Phrase.cin",          L"聯想詞彙表" },
    { L"dayi-custom",           L"DAYI-CUSTOM.txt",     L"大易自建詞庫" },
    { L"dayi-custom-table",     L"DAYI-CUSTOM.cin",     L"大易自建詞庫（碼表）" },
    { L"array-custom",          L"ARRAY-CUSTOM.txt",    L"行列自建詞庫" },
    { L"array-custom-table",    L"ARRAY-CUSTOM.cin",    L"行列自建詞庫（碼表）" },
    { L"phonetic-custom",       L"PHONETIC-CUSTOM.txt", L"注音自建詞庫" },
    { L"phonetic-custom-table", L"PHONETIC-CUSTOM.cin", L"注音自建詞庫（碼表）" },
    { L"generic-custom",        L"GENERIC-CUSTOM.txt",  L"自建輸入法的自建詞庫" },
    { L"generic-custom-table",  L"GENERIC-CUSTOM.cin",  L"自建輸入法的自建詞庫（碼表）" },
    { L"cangjie-custom",        L"CANGJIE-CUSTOM.txt",  L"倉頡自建詞庫" },
    { L"cangjie-custom-table",  L"CANGJIE-CUSTOM.cin",  L"倉頡自建詞庫（碼表）" },
    { L"simplified-chinese",    L"TCSC.cin",            L"繁簡轉換表" },
    { L"character-frequency",   L"TCFreq.cin",          L"字頻表" },
};

// 還原 LIME 的備份檔或合併時，lime.db 內的資料表名稱。輸入法的資料表使用 InputTableName。
struct Row { const wchar_t* table; const wchar_t* label; };

const Row ROWS[] = {
    { L"ngram", L"學習紀錄" }, { L"related", L"LIME 聯想詞" }, { L"dictionary", L"LIME 英文單字" },
    { L"emoji_user", L"表情符號紀錄" }, { L"im", L"LIME 碼表資訊" },
    { L"table_decision", L"輸入法的安裝和移除紀錄" }, { L"other-tables", L"其他資料表" },
};

// 沒有還原的資料列和原因。核心的 include/dbserver.h 說明每個原因。
struct Reason { const wchar_t* name; const wchar_t* before; const wchar_t* after; };

const Reason REASONS[] = {
    { L"other-table",    L"備份檔的碼表和目前的碼表不同，",     L" 筆沒有加入" },
    { L"old-table",      L"已換成備份檔的碼表，舊碼表獨有的 ",  L" 筆只留在還原前的備份中" },
    { L"unknown-scores", L"無法確認 ",                          L" 筆次數是不是學習紀錄，因此保留目前的次數" },
    { L"only-in-tables", L"",                                   L" 筆紀錄只在 LIME 的碼表中，沒有加入學習紀錄" },
    { L"unknown-mark",   L"較新的版本標記了 ",                  L" 個詞，這個版本不認得標記，因此沒有加入" },
    { L"unknown-column", L"",                                   L" 筆資料含有這個版本不認得的欄位，只還原了其他欄位" },
    { L"unknown-table",  L"備份檔有 ",                          L" 筆資料來自這個版本不認得的詞表，因此改用內建的順序" },
    { L"not-usable",     L"",                                   L" 筆資料無法使用，因此沒有加入" },
    { L"wrong-type",     L"",                                   L" 筆資料的格式不正確，因此沒有加入" },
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

std::wstring privateFolder()
{
    return LimePrivate::ensureDatabase() ? LimePrivate::folder() + L"\\" : std::wstring();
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
        : data(privateFolder()), roaming(folder(CSIDL_APPDATA)), installed(installedFolder()),
          database(data + L"lime.db"), seed(installed + L"lime.db"),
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
    // 無法使用時回報的原因。個人詞庫無法設定權限時，data 是空的。
    Code problem() const { return !data.empty() ? Code::Io : LimePrivate::busy() ? Code::DatabaseBusy : Code::ReadOnly; }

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

// 檔案的說明。核心的其他文字是技術細節，直接顯示。
std::wstring detailText(const Entry& entry)
{
    if (entry.detail == L"changed") return L"其他程式剛才變更了這個檔案";
    if (entry.detail == L"not-merged") return {};
    if (!entry.detail.compare(0, 6, L"added ")) return L"加入 " + entry.detail.substr(6) + L" 行";
    return entry.detail;
}

std::wstring list(const Entries& entries, Part part, Status status)
{
    std::wstring text;
    for (const auto& entry : entries)
        if (entry.part == part && entry.status == status)
        {
            const std::wstring detail = detailText(entry);
            text += L"\n　" + label(entry) + (detail.empty() ? L"" : L"：" + detail);
        }
    return text;
}

// detail 是以空格分開的文字，例如「merged supplied-pairs=12」。
std::vector<std::wstring> words(const std::wstring& detail)
{
    std::wistringstream stream(detail);
    std::vector<std::wstring> result;
    for (std::wstring word; stream >> word;) result.push_back(word);
    return result;
}

bool has(const Entry& entry, const wchar_t* wanted)
{
    for (const auto& word : words(entry.detail)) if (word == wanted) return true;
    return false;
}

// 「name=數字」的數字。沒有這個名稱時是空字串。
std::wstring number(const Entry& entry, const std::wstring& name)
{
    for (const auto& word : words(entry.detail))
        if (word.size() > name.size() + 1 && !word.compare(0, name.size(), name) && word[name.size()] == L'=')
            return word.substr(name.size() + 1);
    return {};
}

// 找出中斷的變更。LIME 在變更資料時建立備份，就會留下這個檔案。
bool interrupted(const Entries& entries)
{
    for (const auto& entry : entries)
        if (entry.part == Part::Package && has(entry, L"interrupted-change")) return true;
    return false;
}

bool fromLime(const Entries& entries)
{
    for (const auto& entry : entries)
        if (entry.part == Part::Rows || (entry.part == Part::Package && entry.status == Status::Done &&
            !entry.detail.compare(0, 5, L"LIME "))) return true;
    return false;
}

std::wstring join(const std::vector<std::wstring>& names)
{
    std::wstring text;
    for (const auto& name : names) text += (text.empty() ? L"" : L"、") + name;
    return text;
}

// 併入 LIME 資料的結果。核心列為 Done 的數字只是資訊，不在這裡顯示。
std::wstring rowsText(const Entries& entries, bool merging = false)
{
    std::wstring text, partial, failed, unknown;
    std::vector<std::wstring> merged, stored, kept, newer, removed;
    for (const auto& entry : entries)
    {
        if (entry.part != Part::Rows) continue;
        const bool done = entry.status == Status::Done || entry.status == Status::Partial;
        if (entry.name == L"ngram" && done)
        {
            const auto phrases = number(entry, L"phrases"), pairs = number(entry, L"pairs");
            text += L"\n學習紀錄：已併入";
            if (!phrases.empty() && !pairs.empty() && (phrases != L"0" || pairs != L"0"))
                text += L"。LIME 碼表中有 " + phrases + L" 個詞和 " + pairs + L" 組相鄰詞的紀錄";
            const auto own = number(entry, L"own-pairs"), deleted = number(entry, L"deleted-pairs");
            if (!own.empty()) text += L"\n您在 LIME 新增的聯想詞：已加入 " + own + L" 組";
            if (!deleted.empty()) text += L"\n您在 LIME 刪除的聯想詞：" + deleted + L" 組不再列出";
            const auto tooLong = number(entry, L"long");
            if (!tooLong.empty() && tooLong != L"0")
                partial += L"\n　" + label(entry) + L"：" + tooLong + L" 筆紀錄的詞超過八個字，因此沒有加入";
        }
        else if (done && has(entry, L"removed")) removed.push_back(label(entry));
        // 成功時，這份紀錄的作用已列在移除的輸入法中。
        else if (entry.name == L"table_decision" && done) {}
        else if (entry.name == L"cj" && done) stored.push_back(L"倉頡的選字次數");
        else if (done) (has(entry, L"unused") || entry.name == L"related" || entry.name == L"dictionary" ? stored : merged).push_back(label(entry));
        else if (entry.status == Status::Kept && entry.name != L"ngram") (has(entry, L"newer-table") ? newer : kept).push_back(label(entry));
        else if (entry.status == Status::Ignored) unknown = number(entry, L"tables");
        else if (entry.status == Status::Failed)
            failed += L"\n　" + label(entry) + (has(entry, L"other-columns") ? L"：缺少必要的欄位" :
                has(entry, L"newer-list") ? L"：備份檔來自較新的版本，因此保留目前的內容" : L"：" + entry.detail);
        if (entry.status == Status::Partial)
            for (const auto& word : words(entry.detail))
                for (const auto& reason : REASONS)
                {
                    const std::wstring start = std::wstring(reason.name) + L"=";
                    if (!word.compare(0, start.size(), start))
                        partial += L"\n　" + label(entry) + L"：" + reason.before + word.substr(start.size()) + reason.after;
                }
    }
    if (!merged.empty()) text += L"\n使用次數已併入：" + join(merged);
    if (!stored.empty()) text += L"\n已存入詞庫，供自建輸入法選用，或還原到 LIME 時使用：" + join(stored);
    if (!removed.empty()) text += L"\n您在 LIME 移除了這些輸入法，因此不再保留：" + join(removed);
    if (!kept.empty()) text += L"\n備份檔沒有資料，因此保留目前的內容：" + join(kept);
    if (!newer.empty()) text += L"\n目前的內容較新，因此保留：" + join(newer);
    const std::wstring task = merging ? L"加入" : L"還原";
    if (!partial.empty()) text += L"\n\n下列資料只" + task + L"了一部分：" + partial;
    if (!failed.empty()) text += L"\n\n下列資料沒有" + task + L"：" + failed;
    if (!unknown.empty()) text += L"\n\n備份檔有 " + unknown + L" 個資料表是這個版本不認得的，因此沒有" + task + L"。";
    for (const auto& entry : entries)
        if (entry.part == Part::Package && has(entry, L"repaired"))
            text += L"\n\nLIME 建立備份時正在變更資料。DIME 已修復備份檔的資料，再併入詞庫。";
    if (interrupted(entries))
        text += L"\n\nLIME 建立備份時正在變更資料，這項變更可能不完整。請檢查結果。若有缺少的資料，請在 LIME 重新備份，再還原一次。";
    return text;
}
}

namespace
{
// 備份、還原和更新依序執行。核心的維護鎖定會讓後來的工作失敗，因此先在這裡等候。
std::mutex work;
std::mutex closingGuard;
std::condition_variable closingChanged;
bool closing = false;
std::thread upgrading;
}

int upgrade()
{
    std::lock_guard<std::mutex> lock(work);
    const Profile profile;
    // 還沒有個人詞庫時，DIME 會複製安裝的詞庫。
    const auto exists = [](LimeStore::Text file) {
        return GetFileAttributesW(copy(file).c_str()) != INVALID_FILE_ATTRIBUTES;
    };
    if (!profile.valid() || !exists(profile.value.database) || !exists(profile.value.seed)) return 1;
    return LimeStore::lime_model_upgrade(profile.value.database, profile.value.seed);
}

void keepUpgrading()
{
    for (int wait = 500; !upgrade() && wait <= 8000; wait *= 2)
    {
        std::unique_lock<std::mutex> lock(closingGuard);
        if (closingChanged.wait_for(lock, std::chrono::milliseconds(wait), [] { return closing; })) return;
    }
}

void startUpgrade()
{
    if (upgrading.joinable()) upgrading.join();
    // 無法建立執行緒時，由下次啟動的 DIME 更新。
    try { upgrading = std::thread(keepUpgrading); }
    catch (const std::system_error&) {}
}

void finishUpgrade()
{
    {
        std::lock_guard<std::mutex> lock(closingGuard);
        closing = true;
    }
    closingChanged.notify_all();
    if (upgrading.joinable()) upgrading.join();
}

Code create(const std::wstring& file, Entries& entries)
{
    std::lock_guard<std::mutex> lock(work);
    const Profile profile;
    if (!profile.valid()) return profile.problem();
    return LimeStore::lime_backup_create(&profile.value, view(fullPath(file)), record, &entries);
}

Code Package::open(const std::wstring& file, Entries& entries)
{
    std::lock_guard<std::mutex> lock(work);
    const Profile profile;
    if (!profile.valid()) return profile.problem();
    LimeStore::lime_restore_close(handle);
    Code code = Code::Internal;
    handle = LimeStore::lime_restore_open(&profile.value, view(fullPath(file)), record, &entries, &code);
    return code;
}

Code Package::apply(Entries& entries)
{
    std::lock_guard<std::mutex> lock(work);
    return handle ? LimeStore::lime_restore_apply(handle, record, &entries) : Code::Internal;
}

Code Package::merge(Entries& entries)
{
    std::lock_guard<std::mutex> lock(work);
    return handle ? LimeStore::lime_restore_merge(handle, record, &entries) : Code::Internal;
}

std::wstring errorText(Code code)
{
    switch (code)
    {
    case Code::Ok:           return L"完成。";
    case Code::Busy:         return L"另一個備份、還原或碼表匯入正在執行。請稍後再試一次。";
    case Code::Updating:     return L"DIME 正在更新詞庫。請在一分鐘後再試一次。磁碟較慢時，更新可能需要幾分鐘。";
    case Code::NoDatabase:   return L"找不到個人詞庫。請先使用 DIME 輸入文字，再備份。";
    case Code::DiskFull:     return L"磁碟空間不足。請清出空間後再試一次。";
    case Code::NotBackup:    return L"這個檔案不是 DIME 或 LIME 的完整備份。";
    case Code::Damaged:      return L"備份檔的內容已損壞。";
    case Code::Newer:        return L"較新版本的 DIME 或 LIME 建立了這個備份檔。請先更新 DIME。";
    case Code::Unsafe:       return L"備份檔含有不安全的內容，DIME 不會還原。";
    case Code::TooLarge:     return L"備份檔的內容超過大小上限，DIME 不會還原。";
    case Code::OtherSchema:  return L"備份檔的資料庫不屬於 DIME 或 LIME，無法還原。";
    case Code::DatabaseBusy: return L"應用程式正在使用個人詞庫。請關閉正在輸入文字的應用程式，再試一次。";
    case Code::LivePath:     return L"DIME 使用這個檔案或資料夾。請選擇其他位置。";
    case Code::Upgrade:      return L"DIME 無法更新舊版資料庫。請重新安裝 DIME 後再試一次。";
    case Code::LiveDatabase: return L"目前的個人詞庫已損壞或格式不正確，因此無法備份，也無法併入 LIME 的資料。您可以從先前的 DIME 備份檔還原。";
    case Code::ReadOnly:     return L"Windows 不允許 DIME 變更個人詞庫。請檢查 %APPDATA%\\DIME\\Private\\lime.db 是不是唯讀檔案，以及您有沒有寫入權限。";
    case Code::Sqlite:       return L"讀取或寫入個人詞庫時發生錯誤。";
    case Code::Io:           return L"無法讀取或寫入檔案。請檢查檔案位置和存取權限。";
    case Code::Argument:     return L"DIME 傳給備份功能的參數不正確，資料沒有變更。請重新安裝 DIME 後再試一次。";
    default:                 return L"發生內部錯誤。";
    }
}

std::wstring errorText(Code code, const Entries& entries)
{
    return errorText(code) + (interrupted(entries)
        ? L"\n\nLIME 建立這個備份檔時正在變更資料，因此備份檔不完整。請在 LIME 重新備份。" : L"");
}

std::wstring label(const Entry& entry)
{
    if (entry.part == Part::Rows)
    {
        std::wstring name = entry.name;
        const std::wstring copy = L"_user";
        const bool user = name.size() > copy.size() && name != L"emoji_user" &&
            !name.compare(name.size() - copy.size(), copy.size(), copy);
        if (user) name.resize(name.size() - copy.size());
        std::wstring text = InputTableName(name);
        for (const auto& row : ROWS) if (name == row.table) text = row.label;
        if (text.empty()) return entry.name;
        return user ? text + L"（清除碼表前保留的紀錄）" : text;
    }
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
    if (fromLime(entries))
    {
        // LIME 6.1 以前的備份檔沒有時間和版本。
        const std::wstring created = createdText(entries);
        std::wstring text = L"這是 LIME 的備份檔。";
        if (!created.empty()) text += L"\n備份時間：" + created;
        if (version.size() > 5) text += L"\n備份版本：" + version;
        return text + L"\n\nDIME 會將 LIME 的學習紀錄和碼表併入目前的個人詞庫，並保留目前的學習紀錄。"
            L"DIME 不使用的 LIME 碼表也會保留，供日後還原到 LIME。\n\nLIME 的設定不會還原。備份後在 LIME 刪除的詞會再次出現。"
            L"\n\nDIME 會先自動備份目前的資料。\n\n確定要還原嗎？";
    }
    std::wstring text = L"備份時間：" + createdText(entries) + L"\n備份版本：" + version +
        L"\n\n備份檔的內容：" + (count(entries, Part::Database, Status::Done) ? L"\n　個人詞庫（含學習紀錄）" : L"") +
        list(entries, Part::Settings, Status::Done) + list(entries, Part::Table, Status::Done);
    if (count(entries, Part::Package, Status::Ignored))
        text += L"\n\n這個版本不認得下列項目，不會還原：" + list(entries, Part::Package, Status::Ignored);
    // 還原前沒有個人詞庫時，自動備份只有設定和碼表。
    if (!count(entries, Part::Database, Status::Done))
        return text + L"\n\n備份檔沒有個人詞庫，因此會保留目前的個人詞庫。還原會取代上列項目。DIME 會先自動備份目前的資料。\n\n確定要還原嗎？";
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
    const bool lime = fromLime(entries);
    text += !count(entries, Part::Database, Status::Done) ? L"備份檔沒有個人詞庫，因此保留目前的個人詞庫" : lime ? L"已併入 LIME 的資料" : L"已還原";
    if (lime) return text + rowsText(entries) + safetyText(entries, true);
    text += L"\n碼表：" + summary(Part::Table, L" 個檔案");
    text += L"\n設定：" + summary(Part::Settings, L" 個檔案");
    if (!complete(entries))
        text += L"\n\n無法還原下列檔案。請依原因處理後，再還原一次。若檔案正在使用中，請先關閉使用它的應用程式。" +
            list(entries, Part::Table, Status::Failed) + list(entries, Part::Settings, Status::Failed);
    if (count(entries, Part::Table, Status::Kept))
        text += L"\n\n備份檔沒有下列碼表，因此保留目前的碼表：" + list(entries, Part::Table, Status::Kept);
    return text + safetyText(entries, true);
}

std::wstring mergeErrorText(Code code, const Entries& content)
{
    switch (code)
    {
    case Code::NoDatabase:   return L"備份檔沒有個人詞庫，因此沒有可以合併的詞語和學習紀錄。";
    case Code::LiveDatabase: return L"目前的個人詞庫已損壞或格式不正確，因此無法合併。您可以從先前的 DIME 備份檔還原。";
    case Code::Unsafe:       return L"備份檔含有不安全的內容，DIME 不會合併。";
    case Code::TooLarge:     return L"備份檔的內容超過大小上限，DIME 不會合併。";
    case Code::OtherSchema:  return L"備份檔的資料庫不屬於 DIME 或 LIME，無法合併。";
    default:                 return errorText(code, content);
    }
}

std::wstring mergeText(const Entries& entries)
{
    std::wstring text = L"個人詞庫：已加入備份檔的資料" + rowsText(entries, true);
    if (count(entries, Part::Table, Status::Done))
        text += L"\n\n下列檔案已加入缺少的內容：" + list(entries, Part::Table, Status::Done);
    if (count(entries, Part::Table, Status::Ignored) || count(entries, Part::Settings, Status::Ignored))
        text += L"\n\n備份檔的下列檔案和目前的不同，因此保留目前的檔案：" +
            list(entries, Part::Table, Status::Ignored) + list(entries, Part::Settings, Status::Ignored);
    if (count(entries, Part::Table, Status::Failed) || count(entries, Part::Settings, Status::Failed))
        text += L"\n\n無法合併下列檔案。請依原因處理後，再合併一次。若檔案正在使用中，請先關閉使用它的應用程式。" +
            list(entries, Part::Table, Status::Failed) + list(entries, Part::Settings, Status::Failed);
    if (count(entries, Part::Package, Status::Ignored) && !interrupted(entries))
        text += L"\n\n這個版本不認得下列項目，因此沒有加入：" + list(entries, Part::Package, Status::Ignored);
    return text + safetyText(entries, true, true);
}

std::wstring safetyText(const Entries& entries, bool finished, bool merging)
{
    const std::wstring task = merging ? L"合併" : L"還原";
    for (const auto& entry : entries)
        if (entry.part == Part::Safety && entry.status == Status::Failed)
            return L"\n\nDIME 必須先備份目前的資料才能" + task + L"，但無法建立這份備份。備份的位置：\n" + entry.name;
    for (const auto& entry : entries)
        if (entry.part == Part::Safety && entry.status == Status::Done && !finished)
            return L"\n\n這次" + task + L"前建立的備份：\n" + entry.name;
        else if (entry.part == Part::Safety && entry.status == Status::Done)
            return L"\n\n" + task + L"前的資料已備份到：\n" + entry.name + (entry.detail.empty()
                ? L"\n若要回復" + task + L"前的資料，請還原這個檔案。DIME 只保留最近 5 份自動備份。"
                : L"\n" + task + L"前的個人詞庫已損壞或格式不正確，因此 DIME 不能還原這份備份。它只供救援資料使用。");
    return {};
}

bool complete(const Entries& entries)
{
    return !count(entries, Part::Table, Status::Failed) && !count(entries, Part::Settings, Status::Failed) &&
        !count(entries, Part::Rows, Status::Failed);
}

bool partial(const Entries& entries)
{
    // Part::Rows 的 Ignored 是這個版本不認得的資料表。
    return count(entries, Part::Rows, Status::Partial) || count(entries, Part::Rows, Status::Ignored) || interrupted(entries);
}
}
#endif
