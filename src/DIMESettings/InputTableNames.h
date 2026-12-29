// InputTableNames.h — lime.db 中各輸入法資料表的名稱。備份結果和自建輸入法的設定使用相同的名稱。
#pragma once
#include <string>

// 找不到時回傳空字串。
inline std::wstring InputTableName(const std::wstring& table)
{
    static const struct { const wchar_t* table; const wchar_t* name; } NAMES[] = {
        { L"cj", L"倉頡" }, { L"cj5", L"倉頡五代" }, { L"dayi", L"大易" },
        { L"lime_cj", L"LIME 倉頡" }, { L"lime_cj5", L"LIME 倉頡五代" }, { L"lime_dayi", L"LIME 大易" },
        { L"lime_phonetic", L"LIME 注音" }, { L"lime_array", L"LIME 行列" }, { L"lime_array_shortcode", L"LIME 行列簡碼" },
        { L"lime_array_special", L"LIME 行列特別碼" },
        { L"array", L"行列" }, { L"array40", L"行列40" }, { L"array10", L"行列10" }, { L"array_shortcode", L"行列簡碼" }, { L"array_special", L"行列特別碼" },
        { L"cj4", L"倉頡四代" }, { L"custom", L"自建" }, { L"ecj", L"速成" }, { L"ez", L"輕鬆" }, { L"hs", L"華象直覺" },
        { L"phonetic", L"注音" }, { L"pinyin", L"拼音" }, { L"scj", L"快倉" }, { L"tricode", L"三碼" }, { L"wb", L"筆順五碼" },
    };
    for (const auto& one : NAMES) if (table == one.table) return one.name;
    return table.compare(0, 7, L"imtable") ? std::wstring() : L"自訂碼表 " + table.substr(7);
}
