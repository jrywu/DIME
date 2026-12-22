// PhoneticTableIndexTest.cpp - every mapping of bpmf-ext.cin through the sorted index
//
// The expected lists come from a separate reader in this file. It does not use the DIME parser.
// The expected character sets come from the README section "字集查詢範圍選項（注音）".
// The same table with "%sorted 0" gives the reference result without the index.
// Set DIME_TEST_INSTALLER_DIR to use a table outside the repository's installer folder.

#include "pch.h"
#include "CppUnitTest.h"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <psapi.h>
#include <set>
#include <string>
#include <thread>
#include <vector>

#ifndef DIME_UNIT_TESTING
#define DIME_UNIT_TESTING
#endif
#include "../File.h"
#include "../TableDictionaryEngine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;

namespace DIMEUnitTests
{
    TEST_CLASS(PhoneticTableIndexTest)
    {
        using Text = std::wstring;
        using Words = std::vector<Text>;
        struct Row { Text code, value; };
        static constexpr LCID locale = 0x0404;

        static fs::path TablePath()
        {
            wchar_t directory[MAX_PATH] = {};
            const DWORD length = GetEnvironmentVariableW(L"DIME_TEST_INSTALLER_DIR", directory, MAX_PATH);
            if (length && length < MAX_PATH) return fs::path(directory) / L"bpmf-ext.cin";
            return fs::path(_CRT_WIDE(__FILE__)).parent_path() / L"..\\..\\installer\\bpmf-ext.cin";
        }

        static Text ReadUtf16(const fs::path& path)
        {
            std::ifstream file(path, std::ios::binary);
            const std::string bytes{ std::istreambuf_iterator<char>(file), {} };
            Assert::IsTrue(bytes.size() > 2 && bytes[0] == '\xff' && bytes[1] == '\xfe');
            return Text(reinterpret_cast<const wchar_t*>(bytes.data() + 2), (bytes.size() - 2) / 2);
        }

        static void WriteUtf16(const fs::path& path, const Text& text)
        {
            std::ofstream file(path, std::ios::binary);
            file.write("\xff\xfe", 2);
            file.write(reinterpret_cast<const char*>(text.data()), text.size() * sizeof(wchar_t));
        }

        // Each %chardef row is "code"<tab>"value".
        static std::vector<Row> ReadRows(const Text& text)
        {
            std::vector<Row> rows;
            bool mapping = false;
            for (size_t start = 0; start < text.size();)
            {
                size_t end = text.find(L'\n', start);
                if (end == Text::npos) end = text.size();
                Text line = text.substr(start, end - start);
                start = end + 1;
                if (!line.empty() && line.back() == L'\r') line.pop_back();
                if (line == L"%chardef begin") { mapping = true; continue; }
                if (line == L"%chardef end") break;
                if (!mapping) continue;
                std::vector<size_t> quote;
                for (size_t i = 0; i < line.size(); ++i) if (line[i] == L'"') quote.push_back(i);
                Assert::AreEqual<size_t>(4, quote.size(), line.c_str());
                rows.push_back({ line.substr(quote[0] + 1, quote[1] - quote[0] - 1),
                                 line.substr(quote[2] + 1, quote[3] - quote[2] - 1) });
            }
            return rows;
        }

        static char32_t CodePoint(const Text& value)
        {
            Assert::IsFalse(value.empty());
            if (IS_HIGH_SURROGATE(value[0]))
            {
                Assert::AreEqual<size_t>(2, value.size(), value.c_str());
                return 0x10000 + ((value[0] - 0xD800) << 10) + (value[1] - 0xDC00);
            }
            Assert::AreEqual<size_t>(1, value.size(), value.c_str());
            return value[0];
        }

        // Frequent, less frequent and ETEN Han ranges of CP950.
        static bool IsBig5Han(char32_t point)
        {
            if (point > 0xFFFF) return false;
            const wchar_t ch = static_cast<wchar_t>(point);
            char bytes[4] = {};
            BOOL replaced = FALSE;
            if (WideCharToMultiByte(950, 0, &ch, 1, bytes, 4, nullptr, &replaced) != 2 || replaced) return false;
            wchar_t back = 0;
            if (MultiByteToWideChar(950, MB_ERR_INVALID_CHARS, bytes, 2, &back, 1) != 1 || back != ch) return false;
            const unsigned code = (static_cast<unsigned char>(bytes[0]) << 8) | static_cast<unsigned char>(bytes[1]);
            return (code >= 0xA440 && code <= 0xC67E) || (code >= 0xC940 && code <= 0xF9DC);
        }

        static bool InScope(const Text& value, int scope)
        {
            if (scope == 2) return true;
            const char32_t ch = CodePoint(value);
            // 37 Bopomofo symbols and 4 tone marks.
            if ((ch >= 0x3105 && ch <= 0x3129) || ch == 0x02C7 || ch == 0x02CA || ch == 0x02CB || ch == 0x02D9)
                return true;
            if (scope == 0) return IsBig5Han(ch);
            // ExtA contains the Standard set, including the CP950 compatibility characters.
            return ch == 0x3007 || (ch >= 0x3400 && ch <= 0x4DBF) || (ch >= 0x4E00 && ch <= 0x9FFF) || IsBig5Han(ch);
        }

        struct Table
        {
            CPhoneticFile file;
            std::unique_ptr<CTableDictionaryEngine> engine;
            double loadMs = 0;
            Table(const fs::path& path, int scope) : file(scope)
            {
                const double start = Now();
                Assert::IsTrue(!!file.CreateFile(path.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ));
                engine = std::make_unique<CTableDictionaryEngine>(locale, &file, DICTIONARY_TYPE::CIN_DICTIONARY);
                engine->ParseConfig(IME_MODE::IME_MODE_PHONETIC);
                loadMs = Now() - start;
            }
        };

        static double Now()
        {
            LARGE_INTEGER count, frequency;
            QueryPerformanceCounter(&count);
            QueryPerformanceFrequency(&frequency);
            return count.QuadPart * 1000.0 / frequency.QuadPart;
        }

        static Words Lookup(CTableDictionaryEngine& engine, const Text& code, bool wildcard = false)
        {
            CStringRange key;
            key.Set(code.c_str(), code.size());
            CDIMEArray<CCandidateListItem> items;
            if (wildcard) engine.CollectWordForWildcard(&key, &items);
            else engine.CollectWord(&key, &items);
            Words words;
            for (UINT i = 0; i < items.Count(); ++i)
            {
                const auto& word = items.GetAt(i)->_ItemString;
                words.emplace_back(word.Get(), word.GetLength());
            }
            return words;
        }

        static Text Describe(const Text& code, const Words& expected, const Words& actual)
        {
            auto hex = [](const Words& words) {
                Text out;
                for (size_t i = 0; i < words.size() && i < 12; ++i)
                {
                    wchar_t point[16];
                    swprintf_s(point, L" U+%04X", static_cast<unsigned>(CodePoint(words[i])));
                    out += point;
                }
                return out;
            };
            size_t at = 0;
            while (at < expected.size() && at < actual.size() && expected[at] == actual[at]) ++at;
            const auto tail = [at](const Words& words) { return Words(words.begin() + at, words.end()); };
            return code + L": expected " + std::to_wstring(expected.size()) + L", got " + std::to_wstring(actual.size()) +
                L", first difference at " + std::to_wstring(at) + L", expected" + hex(tail(expected)) +
                L", got" + hex(tail(actual)) + L"\n";
        }

        // Lookups only read the engine and the buffer. Threads keep the unindexed comparison short.
        static void Compare(CTableDictionaryEngine& engine, const std::map<Text, Words>& expected,
            bool wildcard, const wchar_t* label)
        {
            std::vector<const std::pair<const Text, Words>*> cases;
            for (const auto& item : expected) cases.push_back(&item);
            std::atomic<size_t> next{ 0 }, failed{ 0 };
            std::mutex lock;
            Text report;
            std::vector<std::thread> threads;
            const unsigned count = (std::max)(1u, std::thread::hardware_concurrency());
            for (unsigned t = 0; t < count; ++t)
                threads.emplace_back([&] {
                    for (size_t i; (i = next++) < cases.size();)
                    {
                        const Words actual = Lookup(engine, cases[i]->first, wildcard);
                        if (actual == cases[i]->second) continue;
                        std::lock_guard<std::mutex> guard(lock);
                        if (failed++ < 10) report += Describe(cases[i]->first, cases[i]->second, actual);
                    }
                });
            for (auto& thread : threads) thread.join();
            if (failed)
            {
                report = Text(label) + L": " + std::to_wstring(failed.load()) + L" of " +
                    std::to_wstring(cases.size()) + L" lookups differ\n" + report;
                Logger::WriteMessage(report.c_str());
                Assert::Fail(report.c_str());
            }
        }

        static bool Matches(const Text& pattern, const Text& code)
        {
            if (!pattern.empty() && pattern.back() == L'*')
                return code.compare(0, pattern.size() - 1, pattern, 0, pattern.size() - 1) == 0;
            if (pattern.size() != code.size()) return false;
            for (size_t i = 0; i < code.size(); ++i)
                if (pattern[i] != L'?' && pattern[i] != code[i]) return false;
            return true;
        }

        // Wildcard results keep file order and list each character once.
        static std::map<Text, Words> WildcardCases(const std::vector<Row>& rows)
        {
            std::set<Text> patterns = { L",*", L"-*", L".*", L"/*", L";*", L"3*", L"4*", L"6*", L"7*",
                L"?", L"??", L"5?/", L"?u4", L"zp?", L"zzz*", L"=*" };
            for (const auto& row : rows)
                if (row.code.size() >= 2) patterns.insert(row.code.substr(0, 2) + L"*");
            std::map<Text, Words> result;
            std::map<Text, std::set<Text>> seen;
            for (const auto& pattern : patterns) result[pattern];
            for (const auto& row : rows)
                for (const auto& pattern : patterns)
                    if (Matches(pattern, row.code) && seen[pattern].insert(row.value).second)
                        result[pattern].push_back(row.value);
            return result;
        }

        // The engine finds a code by its first key and stops at the first different code.
        static void CheckOrder(const std::vector<Row>& rows, const wchar_t* label)
        {
            auto compare = [](const Text& a, const Text& b) {
                return CompareStringW(locale, NORM_IGNORECASE, a.c_str(), static_cast<int>(a.size()),
                    b.c_str(), static_cast<int>(b.size()));
            };
            std::set<Text> codes;
            std::set<wchar_t> initials;
            Text last;
            size_t inversions = 0, ordinalInversions = 0;
            for (const auto& row : rows)
            {
                if (row.code == last) continue;
                Assert::IsTrue(codes.insert(row.code).second, (L"code is not contiguous: " + row.code).c_str());
                if (last.empty() || towupper(last[0]) != towupper(row.code[0]))
                    Assert::IsTrue(initials.insert(towupper(row.code[0])).second,
                        (L"first key is not contiguous: " + row.code).c_str());
                if (!last.empty())
                {
                    Assert::AreNotEqual(CSTR_EQUAL, compare(last, row.code), row.code.c_str());
                    if (compare(last, row.code) == CSTR_GREATER_THAN) ++inversions;
                    if (_wcsicmp(last.c_str(), row.code.c_str()) > 0) ++ordinalInversions;
                }
                last = row.code;
            }
            // The distinct codes must also be distinct under the comparison of the early stop.
            std::vector<Text> ordered(codes.begin(), codes.end());
            std::sort(ordered.begin(), ordered.end(), [&](const Text& a, const Text& b) { return compare(a, b) == CSTR_LESS_THAN; });
            for (size_t i = 1; i < ordered.size(); ++i)
                Assert::AreNotEqual(CSTR_EQUAL, compare(ordered[i - 1], ordered[i]), ordered[i].c_str());
            Assert::AreEqual<size_t>(0, ordinalInversions);
            Logger::WriteMessage((Text(label) + L": adjacent codes out of CompareString order " +
                std::to_wstring(inversions) + L", out of code point order 0\n").c_str());
        }

        static void CheckIndex(Table& table, const std::vector<Row>& rows)
        {
            Assert::IsTrue(table.engine->IsSortedForTest());
            const auto* index = table.engine->RadicalIndexMapForTest();
            Assert::IsNotNull(index);
            std::set<wchar_t> initials;
            for (const auto& row : rows) initials.insert(towupper(row.code[0]));
            Assert::AreEqual(initials.size(), index->size());
            const wchar_t* text = table.file.GetReadBufferPointer();
            for (const wchar_t initial : initials)
            {
                const auto found = index->find(initial);
                Assert::IsTrue(found != index->end());
                const size_t offset = found->second;
                Assert::IsTrue(offset > 2 && text[offset] == L'"' && towupper(text[offset + 1]) == initial);
                // The offset is the first row of the group.
                size_t previous = offset - 1;
                while (previous > 0 && text[previous - 1] != L'\n') --previous;
                Assert::IsFalse(text[previous] == L'"' && towupper(text[previous + 1]) == initial);
            }
        }

        static void RunScope(int scope, const wchar_t* label, size_t expectedRows, size_t expectedCharacters)
        {
            const fs::path source = TablePath();
            const Text text = ReadUtf16(source);
            const auto all = ReadRows(text);
            std::vector<Row> rows;
            std::map<Text, Words> expected;
            std::set<Text> characters;
            for (const auto& row : all)
            {
                expected[row.code];
                if (!InScope(row.value, scope)) continue;
                rows.push_back(row);
                expected[row.code].push_back(row.value);
                characters.insert(row.value);
            }
            // The counts in the README table.
            Assert::AreEqual(expectedRows, rows.size());
            Assert::AreEqual(expectedCharacters, characters.size());
            CheckOrder(rows, label);

            Text unsorted = text;
            const size_t directive = unsorted.find(L"%sorted\t1");
            Assert::IsTrue(directive != Text::npos);
            Assert::IsTrue(unsorted.find(L"%sorted", directive + 1) == Text::npos);
            unsorted[directive + 8] = L'0';
            const fs::path copy = fs::temp_directory_path() /
                (L"DimeBpmf-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(scope) + L".cin");
            struct Cleanup { fs::path path; ~Cleanup() { std::error_code error; fs::remove(path, error); } } cleanup{ copy };
            WriteUtf16(copy, unsorted);

            Table indexed(source, scope);
            Table plain(copy, scope);
            CheckIndex(indexed, rows);
            Assert::IsFalse(plain.engine->IsSortedForTest());
            Assert::IsTrue(plain.engine->RadicalIndexMapForTest()->empty());

            // Absent codes: a longer code, a shorter gap, a key with no group and an uppercase form.
            for (const Text& code : { Text(L"zzzz"), Text(L",,,,"), Text(L"1111"), Text(L"a;;"),
                     Text(L"="), Text(L"=a"), rows.back().code + L"7", all.back().code + L"7" })
            {
                Assert::IsTrue(std::none_of(all.begin(), all.end(), [&](const Row& row) { return row.code == code; }), code.c_str());
                expected[code];
            }
            expected[L"5J/"] = expected.at(L"5j/");
            expected[L"ZP6"] = expected.at(L"zp6");

            Assert::IsFalse(expected.at(rows.front().code).empty());
            Assert::IsFalse(expected.at(rows.back().code).empty());
            Compare(*indexed.engine, expected, false, L"sorted exact");
            Compare(*plain.engine, expected, false, L"unsorted exact");
            const auto wildcards = WildcardCases(rows);
            Compare(*indexed.engine, wildcards, true, L"sorted wildcard");
            Compare(*plain.engine, wildcards, true, L"unsorted wildcard");

            // Time one thread on every eighth code.
            auto time = [&](CTableDictionaryEngine& engine, size_t& lookups) {
                size_t position = 0;
                lookups = 0;
                const double start = Now();
                for (const auto& item : expected)
                    if (position++ % 8 == 0) { Lookup(engine, item.first); ++lookups; }
                return (Now() - start) / lookups;
            };
            size_t lookups = 0;
            const double fast = time(*indexed.engine, lookups);
            const double slow = time(*plain.engine, lookups);

            size_t prefixes = 0;
            for (auto it = expected.begin(); it != expected.end(); ++it)
            {
                const auto after = std::next(it);
                if (!it->second.empty() && after != expected.end() && after->first.compare(0, it->first.size(), it->first) == 0)
                    ++prefixes;
            }
            wchar_t message[512];
            swprintf_s(message, L"%s: rows %zu, characters %zu, exact lookups %zu, wildcard lookups %zu, prefix codes %zu\n"
                L"%s: load %.1f ms indexed, %.1f ms unindexed; mean lookup %.3f ms indexed, %.3f ms unindexed (%zu codes)\n",
                label, rows.size(), characters.size(), expected.size(), wildcards.size(), prefixes,
                label, indexed.loadMs, plain.loadMs, fast, slow, lookups);
            Logger::WriteMessage(message);
        }

    public:
        TEST_METHOD(EveryMappingStandardSet)
        {
            RunScope(0, L"Standard", 17077, 13101);
        }

        TEST_METHOD(EveryMappingUnicodeExtA)
        {
            RunScope(1, L"ExtA", 35564, 27256);
        }

        TEST_METHOD(EveryMappingUnicodeExtAB)
        {
            RunScope(2, L"ExtAB", 97925, 81259);
        }

        TEST_METHOD(WildcardKeepsCharactersThatCompareEqual)
        {
            Table table(TablePath(), 2);
            const Words words = Lookup(*table.engine, L"rm*", true);
            Assert::IsTrue(std::find(words.begin(), words.end(), Text(L"\x9F9C")) != words.end());
            Assert::IsTrue(std::find(words.begin(), words.end(), Text(L"\xF907")) != words.end());
        }

        static size_t PrivateBytes()
        {
            PROCESS_MEMORY_COUNTERS_EX counters = {};
            GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters));
            return counters.PrivateUsage;
        }

        // One process measures one table and one scope for scripts\benchmark_bpmf_sorted_index.ps1.
        // The method does nothing in a normal test run.
        TEST_METHOD(BenchmarkTableFromEnvironment)
        {
            wchar_t table[MAX_PATH] = {}, output[MAX_PATH] = {}, number[16] = {};
            if (!GetEnvironmentVariableW(L"DIME_BENCH_TABLE", table, MAX_PATH)) return;
            Assert::IsTrue(GetEnvironmentVariableW(L"DIME_BENCH_OUT", output, MAX_PATH) > 0);
            Assert::IsTrue(GetEnvironmentVariableW(L"DIME_BENCH_SCOPE", number, ARRAYSIZE(number)) > 0);
            const int scope = _wtoi(number);

            // Load first, so the memory and load time do not include the reader of this test.
            const size_t before = PrivateBytes();
            auto loaded = std::make_unique<Table>(table, scope);
            const size_t after = PrivateBytes();
            auto& engine = *loaded->engine;

            std::wofstream file{ fs::path(output) };
            auto write = [&](const std::wstring& metric, double value) { file << metric << L',' << value << L'\n'; };
            write(L"load_first_ms", loaded->loadMs);
            write(L"private_bytes", static_cast<double>(after - before));
            write(L"index_entries", static_cast<double>(engine.RadicalIndexMapForTest()->size()));
            std::vector<double> loads;
            for (int i = 0; i < 9; ++i) loads.push_back(Table(table, scope).loadMs);
            std::sort(loads.begin(), loads.end());
            write(L"load_repeat_ms", loads[loads.size() / 2]);

            std::vector<Text> codes;
            std::set<Text> seen;
            for (const auto& row : ReadRows(ReadUtf16(table)))
                if (InScope(row.value, scope) && seen.insert(row.code).second) codes.push_back(row.code);

            auto time = [&](const Text& code, bool wildcard) {
                const double start = Now();
                Lookup(engine, code, wildcard);
                return Now() - start;
            };
            for (const auto& code : codes) write(L"exact|" + code, time(code, false));
            write(L"start|" + codes.front(), time(codes.front(), false));
            write(L"middle|" + codes[codes.size() / 2], time(codes[codes.size() / 2], false));
            write(L"end|" + codes.back(), time(codes.back(), false));
            // Absent codes: first group, middle group, last group and a key with no group.
            for (const wchar_t* code : { L",,,,", L"1111", L"a;;", L"g;;;", L"zzzz", L"=" })
            {
                Assert::IsFalse(seen.count(code) != 0);
                write(Text(L"absent|") + code, time(code, false));
            }
            for (const wchar_t* code : { L"1*", L"5*", L"a*", L"m*", L"z*", L"5j*", L"su*", L"zp*" })
                write(Text(L"prefix|") + code, time(code, true));
            for (const wchar_t* code : { L"?u3", L"5?/", L"??4", L"s?3", L"*3" })
                write(Text(L"wildcard|") + code, time(code, true));
            for (const Text syllable : { Text(L"5j/"), Text(L"su3"), Text(L"cl3"), Text(L"ji3"), Text(L"vu;4"), Text(L"zp6") })
            {
                Assert::IsTrue(seen.count(syllable) != 0, syllable.c_str());
                // Default settings: one exact lookup for the complete syllable.
                write(L"type_default|" + syllable, time(syllable, false));
                // Auto compose: a prefix lookup after each key, including the last key.
                double total = 0, worst = 0;
                for (size_t length = 1; length <= syllable.size(); ++length)
                {
                    const double one = time(syllable.substr(0, length) + L"*", true);
                    total += one;
                    worst = (std::max)(worst, one);
                }
                write(L"type_auto_total|" + syllable, total);
                write(L"type_auto_worst_key|" + syllable, worst);
            }
            file.close();
            Assert::IsTrue(!file.fail());
        }

        // For every code, each set keeps all candidates of the smaller set, in the same order.
        TEST_METHOD(EachCharacterSetContainsTheSmallerSet)
        {
            const fs::path path = TablePath();
            Table standard(path, 0), extA(path, 1), extAB(path, 2);
            std::set<Text> codes;
            for (const auto& row : ReadRows(ReadUtf16(path))) codes.insert(row.code);
            for (const auto& code : codes)
            {
                const Words fewest = Lookup(*standard.engine, code);
                const Words more = Lookup(*extA.engine, code);
                const Words most = Lookup(*extAB.engine, code);
                auto contains = [](const Words& outer, const Words& inner) {
                    size_t at = 0;
                    for (const auto& word : outer)
                        if (at < inner.size() && word == inner[at]) ++at;
                    return at == inner.size();
                };
                Assert::IsTrue(contains(more, fewest), (L"ExtA misses a Standard candidate: " + code).c_str());
                Assert::IsTrue(contains(most, more), (L"ExtAB misses an ExtA candidate: " + code).c_str());
            }
        }

        // A row placed after its group shows that the indexed lookup of this table stops early.
        TEST_METHOD(SortedTableStopsAtTheFirstDifferentCode)
        {
            Text text = ReadUtf16(TablePath());
            const auto rows = ReadRows(text);
            const Text code = rows.front().code;
            // Put the probe after the other codes of the same first key, so the index does not move.
            const auto next = std::find_if(rows.begin(), rows.end(),
                [&](const Row& row) { return row.code[0] != code[0]; });
            Assert::IsTrue(next != rows.end());
            Assert::IsTrue(std::any_of(rows.begin(), next, [&](const Row& row) { return row.code != code; }));
            const size_t position = text.find(L"\n\"" + next->code + L"\"\t", text.find(L"%chardef begin"));
            Assert::IsTrue(position != Text::npos);
            text.insert(position + 1, L"\"" + code + L"\"\t\"\x6E2C\"\r\n");
            const fs::path copy = fs::temp_directory_path() /
                (L"DimeBpmf-" + std::to_wstring(GetCurrentProcessId()) + L"-stop.cin");
            struct Cleanup { fs::path path; ~Cleanup() { std::error_code error; fs::remove(path, error); } } cleanup{ copy };

            Words expected;
            for (const auto& row : rows) if (row.code == code) expected.push_back(row.value);
            WriteUtf16(copy, text);
            {
                Table indexed(copy, 2);
                Assert::IsTrue(Lookup(*indexed.engine, code) == expected);
            }
            text[text.find(L"%sorted\t1") + 8] = L'0';
            WriteUtf16(copy, text);
            expected.push_back(L"\x6E2C");
            Table plain(copy, 2);
            Assert::IsTrue(Lookup(*plain.engine, code) == expected);
        }
    };
}
