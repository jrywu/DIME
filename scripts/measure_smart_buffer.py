"""Measure how the buffer length of 智慧選字 changes the committed text. docs/SMART_BUFFER_TEST_REPORT.md has the results.

Purpose: find the shortest buffer that gives the same text as 64 characters, for 大易, 二碼, 倉頡, 行列 30 and 注音.
The simulated user types each code and never selects a candidate.

Two programs do the work:
- smart_buffer_simulation.cpp has only the Rust core and the shift rule of DIME. It has no window and runs on this PC.
- smart_buffer_client.cpp has the real objects of DIME, and they open windows. IT RUNS ONLY IN A VIRTUAL MACHINE.
  Give the name of a running VMPal VM with --vm. Use a test VM.

Use: python -X utf8 scripts/measure_smart_buffer.py --build [--vm NAME]     compile the simulation; with --vm also the client
     python -X utf8 scripts/measure_smart_buffer.py --texts SOURCES --vm NAME [--size N]   make the texts and the keys
     python -X utf8 scripts/measure_smart_buffer.py --run [METHOD ...]     simulate all lengths
     python -X utf8 scripts/measure_smart_buffer.py --run-old [METHOD ...] the same with the rule of DIME before 2.0, for comparison
     python -X utf8 scripts/measure_smart_buffer.py --check [METHOD ...] --vm NAME   compare the simulation with real key events,
                                                                                     and measure the CPU time of the keys
     python -X utf8 scripts/measure_smart_buffer.py --check-refused [METHOD ...] --vm NAME   the same for an application that
                                                                                             refuses the shift
     python -X utf8 scripts/measure_smart_buffer.py --report               calculate the tables
--model is the language model, a lime.db with the table ngram. Without it, the script uses installer/lime.db.
SOURCES is the folder "build" of a checkout that ran evaluate_model_sources.py and had the stories of the model builder.

All files go to build/smart-buffer, which is not in git. In the VM, the files are in C:/buffer-test. The client uses the
Dayi table of the Windows in the VM. Each client has a profile of its own there.
"""
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import shutil
import sqlite3
import subprocess
import time
import urllib.parse
import urllib.request
import xml.etree.ElementTree as tree

ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build/smart-buffer"
CLIENT = WORK / "client"
METHODS = ("dayi", "dayi2", "cj", "array", "phonetic")
LENGTHS = (1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 32, 64, 0)
CHECKED = (1, 2, 4, 8, 14, 16, 32, 64)  # The lengths for the real key events.
REFUSED = (8, 16, 64)                   # The same, for an application that refuses the shift.
PROCESSES = max(1, (os.cpu_count() or 2) // 2)  # On this PC, with a low priority.
VM_PROCESSES = 1   # One core, so that the times are correct and the PC keeps its other cores.
VMPAL = Path(os.environ["ProgramFiles"]) / "VMPal/cli/vmpal.exe"
VM, PLACE = "", "C:\\buffer-test"
START = r"""param($Folder, $Count)
$ErrorActionPreference = 'Stop'
Set-Location $Folder
$running = @()
foreach ($job in (Get-Content jobs.json -Raw | ConvertFrom-Json)) {
    while (@($running | Where-Object { !$_.HasExited }).Count -ge $Count) { Start-Sleep -Milliseconds 100 }
    $root = "$Folder\profile-$($job.name)"
    foreach ($part in 'AppData\Roaming\DIME', 'AppData\Local\DIME', 'Temp') { New-Item -ItemType Directory -Force "$root\$part" | Out-Null }
    $env:USERPROFILE = $root; $env:APPDATA = "$root\AppData\Roaming"; $env:LOCALAPPDATA = "$root\AppData\Local"
    $env:TEMP = $env:TMP = "$root\Temp"; $env:DIME_TEST_INSTALLER_DIR = 'C:\buffer-test\installer'
    $process = Start-Process C:\buffer-test\smart_buffer_client.exe $job.arguments -PassThru -NoNewWindow -RedirectStandardOutput "$($job.name).out" -RedirectStandardError "$($job.name).err"
    $null = $process.Handle  # Without this, there is no exit code.
    $process | Add-Member name2 $job.name
    $running += $process
}
$bad = 0
foreach ($process in $running) {
    $process.WaitForExit()
    if ($process.ExitCode) { $bad = 1; "$($process.name2): exit $($process.ExitCode) " + (Get-Content "$($process.name2).err", "$($process.name2).out" -Tail 5 -Encoding UTF8) }
    Remove-Item -Recurse -Force "profile-$($process.name2)" -ErrorAction SilentlyContinue
}
exit $bad
"""
KINDS = ("news", "technical", "stories", "talk")
# These marks stay in the buffer of 注音. All other text ends the composition.
MARKS = "，、：「」『』（）—…《》〈〉"
HAN = re.compile(r"[\u3400-\u4dbf\u4e00-\u9fff]")
ARTICLES = "半導體 編譯器 作業系統 資料庫 計算機網路 積體電路 雷射 變壓器 內燃機 電池 光纖通訊".split()
CPPUNIT = r'''#pragma once
// A small replacement for the test framework of Visual Studio. The client uses only the fixture of the tests.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#define TEST_CLASS(name) struct name
#define TEST_CLASS_INITIALIZE(name) static void name()
#define TEST_CLASS_CLEANUP(name) static void name()
#define TEST_METHOD(name) void name()
namespace Microsoft { namespace VisualStudio { namespace CppUnitTestFramework {
struct Logger { static void WriteMessage(const char*) {} static void WriteMessage(const wchar_t*) {} };
struct Assert
{
    static void Fail(const wchar_t* text = L"") { std::fprintf(stderr, "failed: %ls\n", text ? text : L""); std::fflush(nullptr); TerminateProcess(GetCurrentProcess(), 9); }
    static void IsTrue(bool value, const wchar_t* text = L"IsTrue") { if (!value) Fail(text); }
    static void IsFalse(bool value, const wchar_t* text = L"IsFalse") { if (value) Fail(text); }
    template<class T> static void IsNull(const T* value, const wchar_t* text = L"IsNull") { if (value) Fail(text); }
    template<class T> static void IsNotNull(const T* value, const wchar_t* text = L"IsNotNull") { if (!value) Fail(text); }
    static void AreEqual(const wchar_t* a, const wchar_t* b, const wchar_t* text = L"AreEqual") { if (wcscmp(a, b)) Fail(text); }
    static void AreEqual(const wchar_t* a, wchar_t* b, const wchar_t* text = L"AreEqual") { if (wcscmp(a, b)) Fail(text); }
    template<class A, class B> static void AreEqual(const A& a, const B& b, const wchar_t* text = L"AreEqual") { if (!(a == b)) Fail(text); }
    static void AreNotEqual(const wchar_t* a, const wchar_t* b, const wchar_t* text = L"AreNotEqual") { if (!wcscmp(a, b)) Fail(text); }
    template<class A, class B> static void AreNotEqual(const A& a, const B& b, const wchar_t* text = L"AreNotEqual") { if (a == b) Fail(text); }
};
}}}
'''


def write(path, lines):
    path.write_text("".join(f"{line}\n" for line in lines), "utf-8", newline="\n")


# ---------------------------------------------------------------- the client

def build(with_client):
    """Compile with a copy of src. One line of the copy is different: a test can set any length."""
    folder = CLIENT
    source = folder / "src"
    (source / "tests").mkdir(parents=True, exist_ok=True)
    (source / "rust/include").mkdir(parents=True, exist_ok=True)
    line = "static size_t SmartBufferLimit() { return size_t(8) << _smartBufferMode; }"
    changed = "static inline size_t TestLimit = 0; static size_t SmartBufferLimit() { return TestLimit ? TestLimit : size_t(8) << _smartBufferMode; }"

    def put(path, data):
        # A file without a change keeps its time, so the next build is short.
        if not path.exists() or path.read_bytes() != data:
            path.write_bytes(data)
    (source / "DIMESettings").mkdir(exist_ok=True)
    for path in [*(ROOT / "src").iterdir(), *(ROOT / "src/DIMESettings").iterdir()]:
        if path.is_file() and path.suffix in (".h", ".cpp"):
            data = path.read_bytes()
            if path.name == "Config.h":
                if data.decode("utf-8-sig").count(line) != 1:
                    raise SystemExit("SmartBufferLimit in src/Config.h changed. Change this script too.")
                data = data.replace(line.encode(), changed.encode())
            put(source / path.relative_to(ROOT / "src"), data)
    for path in (ROOT / "src/tests/pch.h", ROOT / "src/tests/DayiTwoCodeTest.cpp", ROOT / "scripts/smart_buffer_client.cpp"):
        put(source / "tests" / path.name, path.read_bytes())
    for path in (ROOT / "src/rust/include").iterdir():
        put(source / "rust/include" / path.name, path.read_bytes())
    put(folder / "CppUnitTest.h", CPPUNIT.encode("utf-8-sig"))
    newest = lambda paths: max(p.stat().st_mtime for p in paths)
    library = folder / "lime_core.lib"
    if not library.exists() or library.stat().st_mtime < newest((ROOT / "src/rust/src").rglob("*.rs")):
        subprocess.run(["rustc", "--edition", "2024", "--crate-name", "lime_core", "--crate-type", "staticlib", "--target",
                        "x86_64-pc-windows-msvc", "-C", "opt-level=3", "-C", "target-feature=+crt-static", "--cfg", 'feature="model-tests"',
                        str(ROOT / "src/rust/src/lib.rs"), "-o", str(library)], check=True)
    options = "/nologo /O2 /MT /std:c++17 /EHsc /utf-8 /W1 /DUNICODE /D_UNICODE /DNDEBUG /DDIME_RUST_STORE /DDIME_RUST_SELECTION " \
              "/DDIME_RUST_SESSION /DDIME_TWO_CODE /DDIME_EMOJI"
    libraries = " ".join(f"{n}.lib" for n in ("user32 gdi32 advapi32 shell32 ole32 oleaut32 uuid comdlg32 comctl32 shlwapi ntdll userenv "
                                              "ws2_32 dbghelp synchronization").split())
    compile_with([options, f'/I"{source}"', f'"{ROOT / "scripts/smart_buffer_simulation.cpp"}"', f'/Fo"{folder}\\\\"',
                  f'/Fe"{folder}\\smart_buffer_simulation.exe"', "/link /SUBSYSTEM:CONSOLE", f'"{library}"', libraries])
    if not with_client:
        return
    names = [n.get("Include") for n in tree.parse(ROOT / "src/tests/DIMETests.vcxproj").iter() if n.tag.endswith("ClCompile")]
    files = [source / n[2:].lstrip("\\") for n in names if n and n.startswith("..\\")] + [source / "tests/smart_buffer_client.cpp"]
    headers = newest([*source.rglob("*.h"), folder / "CppUnitTest.h"])
    old = [f for f in files if (o := folder / f"{f.stem}.obj").exists() and o.stat().st_mtime > max(headers, f.stat().st_mtime)
           and f.stem != "smart_buffer_client"]
    compile_with([options, "/MP6 /DDIME_UNIT_TESTING /DLIME_UNIT_TESTING", f'/I"{folder}"', f'/I"{source}"',
               *(f'"{f}"' for f in files if f not in old), *(f'"{folder / f.stem}.obj"' for f in old),
               f'/Fo"{folder}\\\\"', f'/Fe"{folder}\\smart_buffer_client.exe"', "/link /SUBSYSTEM:CONSOLE",
               f'"{library}"', libraries])


def compile_with(options):
    folder = CLIENT
    (folder / "build.rsp").write_text("\n".join(options), "utf-8-sig")
    finder = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    studio = subprocess.run([str(finder), "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                             "-property", "installationPath"], check=True, capture_output=True, text=True).stdout.strip()
    command = folder / "build.cmd"
    command.write_text(f'@call "{studio}\\Common7\\Tools\\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 || exit /b 1\n@cl @"{folder}\\build.rsp"\n')
    environment = {k: v for k, v in os.environ.items() if k.lower() != "nodefaultcurrentdirectoryinexepath"}
    subprocess.run([str(command)], check=True, env=environment, cwd=folder)


def vmpal(*arguments, fail=True):
    done = subprocess.run([str(VMPAL), *map(str, arguments)], capture_output=True, text=True, encoding="utf-8", errors="replace")
    if done.returncode and fail:
        raise SystemExit(f"vmpal {arguments[0]}: exit {done.returncode} {done.stdout[-1500:]} {done.stderr[-1500:]}")
    return done.stdout


def powershell(text, fail=True):
    return vmpal("exec", VM, "--", "powershell.exe", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-Command", text, fail=fail)


def install():
    """Copy the client and the tables to the VM."""
    folder = WORK / "vm"
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "installer").mkdir(parents=True)
    for path in [*(ROOT / "installer").glob("*.cin"), ROOT / "installer/lime.db"]:
        shutil.copy2(path, folder / "installer")
    shutil.copy2(CLIENT / "smart_buffer_client.exe", folder)
    (folder / "start.ps1").write_text(START, "ascii")
    powershell(f"Remove-Item -Recurse -Force {PLACE} -ErrorAction SilentlyContinue; exit 0")
    vmpal("cp", folder, f"{VM}:{PLACE}")
    shutil.rmtree(folder)


def clients(batch, jobs, count=VM_PROCESSES):
    """Run the client in the VM. A job is (method, command, lengths or None, keys, output, other arguments)."""
    folder, there = WORK / f"jobs-{batch}", f"{PLACE}\\jobs-{batch}"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    rows = []
    for method, command, limits, keys, output, other in jobs:
        shutil.copy2(keys, folder / keys.name)
        rows.append(dict(name=output.stem, arguments=[method, command, *([limits] if limits else []), f"{there}\\{keys.name}",
                                                      f"{there}\\{output.name}", *other]))
    (folder / "jobs.json").write_text(json.dumps(rows), "ascii")
    powershell(f"Remove-Item -Recurse -Force {there} -ErrorAction SilentlyContinue; exit 0")
    vmpal("cp", folder, f"{VM}:{there}")
    shutil.rmtree(folder)
    problem = powershell(f"& {PLACE}\\start.ps1 {there} {count}; exit $LASTEXITCODE", fail=False)
    vmpal("cp", f"{VM}:{there}", folder)
    if problem.strip():
        raise SystemExit(problem)
    for *_, output, _ in jobs:
        shutil.move(folder / output.name, output)
    return {output.stem: [json.loads(r) for r in (folder / f"{output.stem}.out").read_text("utf-8").splitlines()] for *_, output, _ in jobs}


# ---------------------------------------------------------------- the texts

def han(text):
    return "".join(HAN.findall(text))


def sentences(text):
    text = re.sub(r"[ \t\u3000\xa0]+", "", text)
    return [s for s in re.split(r"[。！？；!?;\n\r]+", text) if len(han(s)) >= 2]


def wikipedia(folder):
    """The articles in the Taiwan variant. The file keeps the number of each revision."""
    path = folder / "wikipedia.json"
    pages = json.loads(path.read_text("utf-8")) if path.exists() else []
    for title in ARTICLES:
        if title in {p["title"] for p in pages}:
            continue
        query = urllib.parse.urlencode(dict(action="query", prop="extracts|info", explaintext=1, titles=title, variant="zh-tw",
                                            redirects=1, converttitles=1, format="json", formatversion=2, maxlag=5))
        request = urllib.request.Request("https://zh.wikipedia.org/w/api.php?" + query, headers={"User-Agent": "text-sample-script/1.0"})
        with urllib.request.urlopen(request, timeout=60) as response:
            page = json.load(response)["query"]["pages"][0]
        pages.append(dict(title=title, revision=page.get("lastrevid"), text=page.get("extract", "")))
        path.write_text(json.dumps(pages, ensure_ascii=False), "utf-8")
        time.sleep(5)  # The server limits the number of requests.
    return pages


def stories(folder):
    """The five stories, as an earlier model builder read them (commit 10d35b2). The final model does not use them."""
    result, story = defaultdict(str), None
    for name in ("novels_1.txt", "novels_2.txt"):
        for page in (folder / name).read_bytes().decode("utf-8-sig").split("\f"):
            page = re.sub(r"\s", "", page)
            if start := re.search("第([一二三四五六])篇：.*作者：", page):
                story = start[1]
            elif re.search("ISBN|全篇完本作品|︱故事章節", page):
                continue
            elif story and story != "六":
                result[story] += re.sub(r"法務部矯正署矯正機關收容人小說文藝創作合輯\d*|[^。！？」…]{0,20}︱(?:第.{1,3}[章亂]|故事大綱)\d*", "", page)
    return result


def spread(groups, size, usable, seen):
    """Take sentences from all groups in turn: 12 sentences at a time, so that no article has too much weight."""
    rows, total, start = [], 0, 0
    while total < size and any(len(g) > start for _, g in groups):
        for name, group in groups:
            for s in group[start:start + 12]:
                if total < size and han(s) not in seen and usable(s):
                    seen.add(han(s))
                    rows.append((name, s))
                    total += len(han(s))
        start += 12
    return rows


def make_texts(sources, size, side):
    import evaluate_model_sources as old
    from model_sources import conversion
    from build_model_source_variants import WORK as OLD, articles
    OLD.mkdir(parents=True, exist_ok=True)
    for name in ("mofa", "ey", "mac", "mappings", "tatoeba"):
        if not (OLD / name).exists():
            shutil.copy2(sources / "model-tests" / name, OLD / name)
    WORK.mkdir(parents=True, exist_ok=True)
    tables = {}
    for method in ("dayi", "dayi2", "array", "phonetic"):
        table, codes = old.read_table(method)
        tables[method] = {c: list(k) for c, k in codes.items() if k}
    db = sqlite3.connect((ROOT / "installer/lime.db").as_uri() + "?mode=ro", uri=True)
    tables["cj"] = defaultdict(list)
    for code, word in db.execute("SELECT code,word FROM cj ORDER BY _id"):
        if code not in tables["cj"][word]:
            tables["cj"][word].append(code)
    db.close()
    usable = lambda s: all(all(c in t for t in tables.values()) for c in han(s))
    # The model must not have the sentence. It has MozTW, twelve agencies and eight tenths of Tatoeba.
    seen = {han(s) for line in old.moztw() for s in sentences(line)}
    news = [[(f"{n}-{i}", sentences(a)) for i, a in enumerate(articles(n))] for n in ("ey", "mofa", "mac")]
    news = [g for row in zip(*(part[:200] for part in news)) for g in row]
    technical = [(p["title"], sentences(re.sub(r"(?m)^=+.*=+\s*$|\{\\displaystyle.*?\}\s*$", "", p["text"]))) for p in wikipedia(WORK)]
    books = stories(sources / "model-sources-not-used")
    told = [(k, sentences(re.sub(r"「[^」]*」", "\n", t))) for k, t in books.items()]
    spoken = [(k, [s for q in re.findall(r"「([^」]*)」", t) for s in sentences(q)]) for k, t in books.items()]
    changed = conversion()
    import bz2
    lines = sorted({r.split("\t")[2] for r in bz2.decompress((OLD / "tatoeba").read_bytes()).decode().splitlines()}, key=old.digest)
    # The same rule as tatoeba("test") in model_sources.py: the first tenth in the order of the hash.
    lines = [t for t in lines if old.digest(t) * 10 >> 256 == 0 and any(changed.get(c, c) != c for c in han(t))]
    groups = {"news": news, "technical": technical, "stories": told}
    rows = [(kind, name, s) for kind, g in groups.items() for name, s in spread(g, size, usable, seen)]
    rows += [("talk", "story-" + n, s) for n, s in spread(spoken, size // 2, usable, seen)]
    rows += [("talk", "tatoeba", s) for _, s in spread([("tatoeba", [s for t in lines for s in sentences(t)])], size // 2, usable, seen)]
    # The real candidate lists of DIME give the place of each character in each code.
    needed = sorted({c for _, _, s in rows for c in han(s)})
    for method, codes in tables.items():
        write(WORK / f"codes-{method}.txt", sorted({k for c in needed for k in codes[c]}))
    clients("lists", [(m, "lists", None, WORK / f"codes-{m}.txt", WORK / f"lists-{m}.tsv", []) for m in tables])
    lists = {m: read_lists(m) for m in tables}
    fine = {c for c in needed if all(any(c in lists[m][k] for k in tables[m][c]) for m in tables)}
    convert = old.readings(*old.read_table("phonetic"))
    heard = lambda s: all(c in lists["phonetic"].get(k, ()) for run in re.findall(HAN.pattern + "+", s) for c, k in zip(run, convert(run)))
    left = [r for r in rows if set(han(r[2])) <= fine and heard(r[2]) and heard(han(r[2]))]
    print(f"{len(rows) - len(left)} sentences have a character that DIME does not show for a code")
    write(WORK / "sentences.tsv", ["\t".join(r) for r in left])
    chosen = {}
    for method in tables:
        if method != "phonetic":
            # "best" is the code where the character has the best place. "first" is the first code of the table.
            place = lambda c, k: lists[method][k].index(c) if c in lists[method][k] else 9999
            chosen[method, "best"] = {c: min(tables[method][c], key=lambda k: place(c, k)) for c in fine}
            chosen[method, "first"] = {c: next(k for k in tables[method][c] if c in lists[method][k]) for c in fine}
    # The main result uses all sentences. The two side checks use the first sentences of each kind.
    small, totals = [], defaultdict(int)
    for row in left:
        if totals[row[0]] < side:
            totals[row[0]] += len(han(row[2]))
            small.append(row)
    write(WORK / "sentences-small.tsv", ["\t".join(r) for r in small])
    for (method, rule), codes in [*chosen.items(), (("phonetic", "best"), None)]:
        for joined in (False, True) if rule == "best" else (False,):
            out = [tokens(s, codes, convert, joined) for _, _, s in (small if joined or rule == "first" else left)]
            write(WORK / f"keys-{method}-{rule}{'-joined' if joined else ''}.txt", ["\t".join(r) for r in out])
    for kind in KINDS:
        part = [s for k, _, s in left if k == kind]
        runs = [len(r) for s in part for r in re.findall(HAN.pattern + "+", s)]
        print(kind, len(part), "sentences", sum(map(len, map(han, part))), "characters", f"{sum(runs) / len(runs):.1f} in a run")


def read_lists(method):
    result = {}
    for line in (WORK / f"lists-{method}.tsv").read_text("utf-8").split("\n"):
        if line:
            code, words, _ = line.split("\t")
            result[code] = words.split()
    return result


def tokens(sentence, codes, convert, joined):
    """The keys of a sentence. "joined" is a user who types no marks: all characters of the sentence are one run."""
    result = []
    for part in [han(sentence)] if joined else re.findall(HAN.pattern + "+|[" + MARKS + "]|[^" + MARKS + "\u3400-\u4dbf\u4e00-\u9fff]+", sentence):
        if HAN.match(part):
            result += [codes[c] for c in part] if codes else convert(part)
        else:
            result.append(("^" if part in MARKS else "|") + part)
    return result


# ---------------------------------------------------------------- the runs

def variants(method):
    """The shape methods have two rules for the code of a character. "joined" is text without marks."""
    return [f"{method}-best", *([f"{method}-first"] if method != "phonetic" else []), f"{method}-best-joined"]


def read_keys(name):
    return (WORK / f"keys-{name.removesuffix('-old').removesuffix('-refused')}.txt").read_text("utf-8").splitlines()


def simulate(jobs):
    """Run the simulation on this PC. A job is (method, lengths, keys, output, other arguments)."""
    def one(job):
        method, limits, keys, output, other = job
        done = subprocess.run([str(CLIENT / "smart_buffer_simulation.exe"), method, str(MODEL), str(WORK / f"lists-{method}.tsv"), limits,
                               str(keys), str(output), *other], capture_output=True, text=True, encoding="utf-8", errors="replace")
        if done.returncode:
            raise SystemExit(f"{output.name}: exit {done.returncode} {done.stderr[-500:]}")
        print(output.name, f"{time.time() - start:.0f} s", flush=True)
    start = time.time()
    with ThreadPoolExecutor(PROCESSES) as pool:
        list(pool.map(one, jobs))


def run(methods, old=False):
    """Simulate all lengths. Each method has parts, so that the long jobs end at the same time."""
    parts, jobs, rule, end = PROCESSES, [], ["old"] if old else [], "-old" if old else ""
    # An application can refuse to move the start of the composition. Then DIME keeps the text until 64 characters.
    groups = [(m, "", variants(m), ["events"]) for m in methods] + \
             [(m, "-refused", [f"{m}-best", f"{m}-best-joined"], ["refused"]) for m in methods]
    for part in range(parts):
        for method, kind, names, options in groups:
            lines = [line for name in names for line in (WORK / f"keys-{name}.txt").read_text("utf-8").splitlines()]
            keys = WORK / f"part-{method}{kind}{end}-{part}.txt"
            write(keys, lines[part::parts])
            jobs.append((method, ",".join(map(str, LENGTHS)), keys, keys.with_suffix(".tsv"), [*options, *rule]))
    simulate(jobs)
    for method, kind, names, _ in groups:
        found = {}
        for part in range(parts):
            for line in (WORK / f"part-{method}{kind}{end}-{part}.tsv").read_text("utf-8").split("\n"):
                if line:
                    limit, number, rest = line.split("\t", 2)
                    found[int(limit), int(number) * parts + part] = rest
        start = 0
        for name in names:
            count = len((WORK / f"keys-{name}.txt").read_text("utf-8").splitlines())
            write(WORK / f"out-{name}{kind}{end}.tsv", [f"{n}\t{i}\t{found[n, start + i]}" for n in LENGTHS for i in range(count)])
            start += count
        print(method + kind, "finished", flush=True)


def check(methods, characters, rounds, refused=False):
    """Compare the text after each character: the simulation, and CDIME with real key events. Keep the CPU time of each key.

    The sample has normal sentences, and one long sentence without marks of three kinds. The long sentences fill the
    longest buffer. Each round has all lengths, in the opposite order of the round before.
    """
    CHECKS, other, end = (REFUSED, ["refused"], "-refused") if refused else (CHECKED, [], "")
    kinds = {n: [line.split("\t")[0] for line in (WORK / f"sentences{n}.tsv").read_text("utf-8").splitlines()] for n in ("", "-small")}

    def typed(method, line):
        # The check types the marks that have a key in 注音.
        return all(p[0] != "|" and (p[0] != "^" or method != "phonetic" or p[1:] in "，：") for p in line.split("\t"))

    order, jobs = [n for r in range(rounds) for n in (CHECKS[::-1] if r % 2 else CHECKS)], []
    for method in methods:
        sample = []
        for kind in KINDS:
            total = 0
            for k, line in zip(kinds[""], read_keys(f"{method}-best"), strict=True):
                if k == kind and total < characters and typed(method, line):
                    sample.append(line)
                    total += line.count("\t") + 1
        short = len(sample)
        for kind in KINDS:
            sample += [line for k, line in zip(kinds["-small"], read_keys(f"{method}-best-joined"), strict=True)
                       if k == kind and 80 <= line.count("\t") + 1 <= 110][:1]
        keys = WORK / f"check-{method}{end}.txt"
        write(keys, sample)
        (WORK / f"check-{method}{end}.json").write_text(json.dumps(dict(sentences=len(sample), short=short, rounds=rounds,
                                                                   characters=sum(s.count("\t") + 1 for s in sample))), "utf-8")
        jobs.append((method, "session", ",".join(map(str, order)), keys, WORK / f"check-{method}{end}-session.tsv", other))
    simulate([(m, ",".join(map(str, CHECKS)), keys, WORK / f"check-{m}{end}-simulate.tsv", ["trace", *other]) for m, _, _, keys, _, _ in jobs])
    clients(f"check{end}", jobs)
    for method in methods:
        texts = {tuple(r.split("\t")[:2]): r.split("\t")[2].split() for r in (WORK / f"check-{method}{end}-simulate.tsv").read_text("utf-8").splitlines()}
        path, places, different = WORK / f"check-{method}{end}.json", 0, []
        rows = (WORK / f"check-{method}{end}-session.tsv").read_text("utf-8").splitlines()
        for row in rows:
            limit, number, text, _ = row.split("\t")
            places += len(text.split())
            if text.split() != texts[limit, number]:
                different.append(f"{limit}\t{number}\n{text}\n{' '.join(texts[limit, number])}")
        result = json.loads(path.read_text()) | dict(lines=len(rows), places=places, different=len(different))
        assert len(rows) == result["sentences"] * len(order)
        write(WORK / f"check-{method}{end}-different.txt", different)
        path.write_text(json.dumps(result), "utf-8")
        print(f"{method}: {result}", flush=True)


# ---------------------------------------------------------------- the statistics

def load(name):
    """Return length -> [(characters of the text, changes)] for each sentence."""
    result = defaultdict(list)
    for line in (WORK / f"out-{name}.tsv").read_text("utf-8").split("\n"):
        if line:
            limit, _, text, *events = line.split("\t")
            result[int(limit)].append((text.split(), [e.split(",") for e in "".join(events).split()]))
    return result


class Sample:
    """The sentences of one measurement, with the resampled numbers of the sentences for the intervals."""
    def __init__(self, name):
        import numpy
        self.numpy = numpy
        self.rows = [line.split("\t") for line in (WORK / name).read_text("utf-8").splitlines()]
        self.kinds = numpy.array([r[0] for r in self.rows])
        self.size = numpy.array([len(han(r[2])) for r in self.rows])
        draws = numpy.random.default_rng(20261224).integers(0, len(self.rows), (4000, len(self.rows)))
        self.counts = numpy.stack([numpy.bincount(d, minlength=len(self.rows)) for d in draws]).astype(numpy.float32)
        self.totals = self.counts @ self.size

    def rate(self, errors, kind=None):
        part = self.kinds == kind if kind else slice(None)
        return 1000 * float(errors[part].sum()) / float(self.size[part].sum())

    def interval(self, errors):
        """The 95 percent interval of the errors for each 1,000 characters."""
        values = 1000 * (self.counts @ errors.astype(self.numpy.float32)) / self.totals
        return [round(float(v), 2) for v in self.numpy.percentile(values, (2.5, 97.5))]


def report():
    import numpy
    samples = {"": Sample("sentences.tsv"), "-small": Sample("sentences-small.tsv")}
    main = samples[""]
    longer = lambda sizes: {str(n): sum(s for s in sizes if s > n) / sum(sizes) for n in (4, 8, 10, 16, 20, 32, 64)}
    answer = {"sentences": len(main.rows), "characters": int(main.size.sum()), "side_characters": int(samples["-small"].size.sum()),
              "kinds": {k: dict(sentences=int((main.kinds == k).sum()), characters=int(main.size[main.kinds == k].sum())) for k in KINDS},
              "in_longer_runs": longer([len(r) for row in main.rows for r in re.findall(HAN.pattern + "+", row[2])]),
              "in_longer_joined_runs": longer([int(n) for n in samples["-small"].size]), "methods": {}}
    for path in sorted(WORK.glob("out-*.tsv")):
        name = path.stem[4:]
        method = name.split("-")[0]
        sample = samples["-small" if "first" in name or "joined" in name else ""]
        rows, interval, rate = sample.rows, sample.interval, sample.rate
        lists = read_lists(method)
        keys = [line.split("\t") for line in read_keys(name)]
        wanted = []
        for (_, _, s), line in zip(rows, keys):
            letters = iter(han(s))
            wanted.append([None if k[0] in "^|" else next(letters) for k in line])
            assert next(letters, None) is None
        output = load(name)
        entry = answer["methods"][name] = {}
        errors = {n: numpy.array([sum(w is not None and w != t for w, t in zip(want, text, strict=True))
                                  for want, (text, _) in zip(wanted, output[n])]) for n in output}
        first = numpy.array([sum(w is not None and lists[k][0] != w for w, k in zip(want, line)) for want, line in zip(wanted, keys)])
        typed = [(w, lists[k]) for want, line in zip(wanted, keys) for w, k in zip(want, line) if w]
        entry["more_candidates"] = sum(len(x) > 1 for _, x in typed) / len(typed)
        entry["more_big5_candidates"] = sum(sum(bool(c.encode("cp950", "ignore")) for c in x) > 1 for _, x in typed) / len(typed)
        entry["mean_candidates"] = sum(len(x) for _, x in typed) / len(typed)
        entry["first"] = dict(errors=rate(first), interval=interval(first))
        entry["lengths"] = {}
        for n in LENGTHS:
            e, d = errors[n], errors[n] - errors[64]
            entry["lengths"][str(n)] = dict(
                correct=100 - rate(e) / 10, errors=rate(e), wrong=int(e.sum()), interval=interval(e),
                against_64=rate(d), against_64_interval=interval(d),
                against_first_interval=interval(e - first), other_sentences=int(sum(a[0] != b[0] for a, b in zip(output[n], output[64]))),
                kinds={k: rate(e, k) for k in KINDS}, kinds_against_64={k: rate(d, k) for k in KINDS})
        # The rule: the shortest length that has zero in the interval of its difference from 64, together with all longer lengths.
        good = [n for n in LENGTHS if n and n <= 64]
        bad = [n for n in good if n != 64 and not entry["lengths"][str(n)]["against_64_interval"][0] <= 0 <= entry["lengths"][str(n)]["against_64_interval"][1]]
        entry["shortest"] = next(n for n in good if not bad or n > max(bad))
        steps = {}
        for a, b in zip(good, good[1:]):
            steps[f"{a}-{b}"] = dict(cost=rate(errors[a] - errors[b]), interval=interval(errors[a] - errors[b]))
        entry["steps"] = steps
        if "refused" not in name:
            entry["changes"] = changes(wanted, output)
            entry["causes"] = {str(n): causes(wanted, output, n) for n in LENGTHS if n}
    for method in METHODS:
        path = WORK / f"check-{method}.json"
        if path.exists() and "different" in (checked := json.loads(path.read_text())):
            answer["methods"].setdefault(method, {}).update(check=checked, times=times(WORK / f"check-{method}-session.tsv", checked["short"]))
    (WORK / "report.json").write_text(json.dumps(answer, ensure_ascii=False, indent=1), "utf-8")
    show(answer)


def times(path, short):
    """The CPU time of the keys in the long sentences. Each key counts with its shortest time of all rounds: other programs only add time."""
    import numpy
    found = defaultdict(list)
    for line in path.read_text("utf-8").splitlines():
        limit, number, _, values = line.split("\t")
        if int(number) >= short:
            found[int(limit), int(number)].append([[float(v) for v in c.split(",") if v] for c in values.split()])
    table = defaultdict(lambda: dict(key=[], first=[], last=[]))
    for (limit, _), rounds in sorted(found.items()):
        for character in zip(*rounds):
            best = [min(v) for v in zip(*character)]
            table[limit]["key"] += best
            table[limit]["first"].append(best[0])
            table[limit]["last"].append(best[-1])
    return {str(n): {k: dict(mean=float(numpy.mean(v)), median=float(numpy.median(v)), p99=float(numpy.percentile(v, 99)), longest=max(v),
                             count=len(v)) for k, v in t.items()} for n, t in table.items()}


def changes(wanted, output):
    """The changes of earlier characters with an unlimited buffer, and the part that each length keeps."""
    kinds, distances, good = defaultdict(int), defaultdict(lambda: [0, 0, 0]), []
    repaired = []  # The place was wrong when the user typed it, and right at the end.
    damaged = []
    for number, (want, (text, events)) in enumerate(zip(wanted, output[0])):
        shown = {}
        for place, key, old, new in events:
            place, key = int(place), int(key)
            kind = 0 if new == want[place] else 1 if old == want[place] else 2
            kinds[kind] += 1
            distances[key - place][kind] += 1
            shown.setdefault(place, [old, 0])
            shown[place][1] = key - place
        for place, (old, far) in shown.items():
            if old != want[place] and text[place] == want[place]:
                repaired.append((number, place, far))
            elif old == want[place] and text[place] != want[place]:
                damaged.append((number, place, far))
    total = sum(d[0] for d in distances.values())
    reach, need = 0, {}
    for distance in sorted(distances):
        reach += distances[distance][0]
        for part in (.95, .99, 1):
            if part not in need and reach >= part * total - 1e-9:
                need[part] = distance + 1
    kept = {str(n): dict(repaired=sum(output[n][s][0][p] == wanted[s][p] for s, p, _ in repaired) / max(1, len(repaired)),
                         damaged=sum(output[n][s][0][p] != wanted[s][p] for s, p, _ in damaged) / max(1, len(damaged))) for n in LENGTHS}
    return dict(good=kinds[0], bad=kinds[1], neutral=kinds[2], distances={str(d): v for d, v in sorted(distances.items())},
                buffer_for_good_changes={str(k): v for k, v in need.items()}, repaired=len(repaired), damaged=len(damaged), kept=kept)


def causes(wanted, output, length):
    """Why the text differs from the text of an unlimited buffer, for the first different character of each sentence.

    "recalculated": only the limited buffer changed this character after the user typed it, so the character was still in the
    buffer. The new calculation after a shift caused the change. "other": the character was released too early, or it is unclear.
    """
    result = dict(recalculated=0, other=0, right_only_here=0, right_only_unlimited=0)
    for want, (a, here), (b, unlimited) in zip(wanted, output[length], output[0]):
        places = [i for i, (x, y) in enumerate(zip(a, b)) if x != y]
        if places:
            count = lambda events: sum(int(e[0]) == places[0] for e in events)
            result["recalculated" if count(here) > count(unlimited) else "other"] += 1
            result["right_only_here"] += sum(a[i] == want[i] for i in places)
            result["right_only_unlimited"] += sum(b[i] == want[i] for i in places)
    return result


def show(answer):
    print(json.dumps({k: answer[k] for k in ("sentences", "characters", "side_characters", "kinds", "in_longer_runs", "in_longer_joined_runs")}, ensure_ascii=False))
    for name, m in answer["methods"].items():
        if "times" in m:
            print(f"\n{name}: time of a key in ms, mean / 99th percentile; of the last key of a character")
            for n, v in m["times"].items():
                print(f"  {n:>3} {v['key']['mean']:.3f} / {v['key']['p99']:.3f}; {v['last']['mean']:.3f} / {v['last']['p99']:.3f}")
        if "lengths" not in m:
            continue
        print(f"\n{name}: more candidates {m['more_candidates']:.1%} (Big5 {m['more_big5_candidates']:.1%}), first candidate "
              f"{m['first']['errors']:.2f} {m['first']['interval']}, shortest {m['shortest']}")
        for n, v in m["lengths"].items():
            print(f"  {n:>3} {v['correct']:.3f}% {v['errors']:7.2f} {v['interval']}  against 64 {v['against_64']:+.3f} {v['against_64_interval']}"
                  f"  sentences {v['other_sentences']}  " + (f"kept {m['changes']['kept'][n]['repaired']:.3f}  " if "changes" in m else "") + " ".join(f"{k} {x:.2f}" for k, x in v["kinds"].items()))
        if c := m.get("changes"):
            print("  changes", c["good"], c["bad"], c["neutral"], "repaired", c["repaired"], "damaged", c["damaged"], "buffer", c["buffer_for_good_changes"])
            print("  causes", m["causes"])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", action="store_true")
    parser.add_argument("--texts", type=Path)
    parser.add_argument("--wikipedia", action="store_true", help="only get the technical articles")
    parser.add_argument("--size", type=int, default=10000, help="Chinese characters of each kind of text")
    parser.add_argument("--side", type=int, default=3000, help="Chinese characters of each kind for the two side checks")
    for name in ("--run", "--run-old", "--check", "--check-refused"):
        parser.add_argument(name, nargs="*", choices=METHODS)
    parser.add_argument("--report", action="store_true")
    parser.add_argument("--model", type=Path, default=ROOT / "installer/lime.db")
    parser.add_argument("--characters", type=int, default=100, help="characters of each kind for --check")
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--vm", help="the name of the virtual machine for the client")
    args = parser.parse_args()
    global VM, MODEL
    VM, MODEL = args.vm, args.model.resolve()
    if not VM and (args.texts or args.check is not None or args.check_refused is not None):
        parser.error("The client runs only in a virtual machine. Give its name with --vm.")
    print("model", hashlib.sha256(MODEL.read_bytes()).hexdigest()[:16])
    if args.build:
        build(bool(VM))
        if VM:
            install()
    if args.wikipedia:
        WORK.mkdir(parents=True, exist_ok=True)
        print(sum(len(han(p["text"])) for p in wikipedia(WORK)), "characters from Wikipedia")
    if args.texts:
        make_texts(args.texts.resolve(), args.size, args.side)
    if args.run is not None:
        run(args.run or METHODS)
    if args.run_old is not None:
        run(args.run_old or METHODS, True)
    if args.check is not None:
        check(args.check or METHODS, args.characters, args.rounds)
    if args.check_refused is not None:
        check(args.check_refused or METHODS, args.characters, args.rounds, True)
    if args.report:
        report()


if __name__ == "__main__":
    main()
