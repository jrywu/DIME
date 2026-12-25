// 反查字碼的顯示文字。這個檔案不需要視窗或輸入法物件，測試可以直接使用。
#pragma once
#include <map>
#include <string>
#include <vector>

// 以字根名稱列出一個字的全部字碼，中間以「|」分隔。names 的索引是大寫按鍵。
// 沒有名稱的數字鍵顯示數字本身，例如行列符號的 w0。字碼含有其他沒有名稱的按鍵時，不列出這個字碼。
// 如果每個字碼都有這種按鍵，則列出全部字碼，並顯示按鍵本身。lime-core 的 src/reader.rs 使用相同規則。
inline std::wstring ReverseCodeNames(const std::vector<std::wstring>& codes, const std::map<wchar_t, wchar_t*>& names)
{
    std::wstring named, all;
    for (const auto& code : codes)
    {
        if (code.empty()) continue;
        std::wstring text;
        bool complete = true;
        for (const wchar_t key : code)
        {
            const auto name = names.find(key >= L'a' && key <= L'z' ? wchar_t(key - L'a' + L'A') : key);
            if (name != names.end() && name->second && *name->second) { text += name->second; continue; }
            text += key;
            if (key < L'0' || key > L'9') complete = false;
        }
        if (!all.empty()) all += L'|';
        all += text;
        if (!complete) continue;
        if (!named.empty()) named += L'|';
        named += text;
    }
    return named.empty() ? all : named;
}
