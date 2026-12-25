"""Write the shared parts of the manual pages of the DIME website, and check the website.

Use:   python scripts/build_manual.py          write the shared parts, then check
       python scripts/build_manual.py --check  only check

Each page is docs/website/manual/<name>.html. You edit the text between the lines
"<!-- content -->" and "<!-- /content -->". This script writes everything else:
the page head, the top bar, the page list, the title with the links to the sections,
the links to the previous and the next page, and the page end.
To add a page, make a file with only the two lines and the text, and add the page to PAGES.

The check reports links without a target, pictures without a text or with a wrong size,
files without a BOM, ids that occur twice, and parts that load from another server.
"""
import re
import sys
from html import escape
from html.parser import HTMLParser
from pathlib import Path

from PIL import Image

SITE = Path(__file__).resolve().parent.parent / "docs/website"
MANUAL = SITE / "manual"
START, END = "<!-- content -->", "<!-- /content -->"

# group, file, title, description (also the text of the page list on index.html)
PAGES = [
    ("開始", "index", "手冊首頁", "DIME 輸入法的使用手冊。"),
    ("開始", "install", "安裝與升級", "安裝、升級、移除，以及只保留需要的輸入法"),
    ("日常使用", "typing", "打字與選字", "候選視窗、快捷鍵、聯想字、萬用字元和表情符號"),
    ("日常使用", "smart-selection", "智慧選字", "改字、加詞和學習方式"),
    ("日常使用", "methods", "各輸入法的用法", "大易、行列、注音、倉頡和自建的專屬功能"),
    ("日常使用", "settings", "設定", "每個設定選項的作用"),
    ("資料與進階", "phrases", "自建詞庫", "詞庫的寫法、檢查、匯入和匯出"),
    ("資料與進階", "backup", "備份與還原", "換電腦、還原萊姆的備份和刪除學習紀錄"),
    ("資料與進階", "tables", "自訂碼表", "碼表的格式、範例和載入方法"),
    ("支援", "troubleshooting", "疑難排解", "輸入法沒有出現、查不到字等問題的處理步驟"),
    ("支援", "faq", "常見問題", "選字方式、網路、同步、表情符號和遊戲"),
    ("說明", "privacy", "隱私說明", "DIME 記錄哪些資料、存在哪裡，以及如何刪除"),
    ("說明", "license", "授權", "授權條款、碼表來源和致謝"),
]


def page_list(current):
    rows, group = [], None
    for number, (name_of_group, file, title, _) in enumerate(PAGES):
        if name_of_group != group:
            if group:
                rows.append("      </ol>")
            rows += [f"      <p>{name_of_group}</p>", "      <ol>"]
            group = name_of_group
        mark = ' aria-current="page"' if file == current else ""
        rows.append(f'        <li><a href="{file}.html"{mark}><span>{number:02}</span>{title}</a></li>')
    return "\n".join(rows + ["      </ol>"])


def frame(file, content):
    pages = [page for page in PAGES if (MANUAL / f"{page[1]}.html").exists()]
    place = next(i for i, page in enumerate(pages) if page[1] == file)
    _, _, title, description = pages[place]
    heading = "使用手冊" if file == "index" else title
    sections = re.findall(r'<h2 id="([^"]+)">(.*?)</h2>', content)
    links = "".join(f'\n        <li><a href="#{key}">{text}</a></li>' for key, text in sections)
    if file == "index" or len(sections) < 2:
        links = ""
    links = f"\n      <ul>{links}\n      </ul>" if links else ""
    turn = []
    for step, name in ((-1, "上一頁"), (1, "下一頁")):
        if 0 <= place + step < len(pages):
            _, other, text, _ = pages[place + step]
            side = "back" if step < 0 else "next"
            turn.append(f'      <a class="{side}" href="{other}.html"><span>{name}</span>{text}</a>')
    return f"""<!DOCTYPE html>
<html lang="zh-Hant-TW">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{heading}：DIME 輸入法{"" if file == "index" else "使用手冊"}</title>
<meta name="description" content="{escape(description)}">
<link rel="icon" type="image/svg+xml" href="../assets/dime-logo-small.svg">
<link rel="stylesheet" href="../assets/site.css">
</head>
<body>

<header class="top">
  <div class="frame">
    <a class="name" href="../index.html"><img src="../assets/dime-logo.svg" alt="">DIME 輸入法</a>
    <a class="button line" href="../index.html#download">下載</a>
  </div>
</header>

<div class="frame manual" id="top">
  <nav class="list" aria-label="手冊頁面">
{page_list(file)}
  </nav>
  <details class="list">
    <summary>手冊目錄</summary>
{page_list(file)}
  </details>

  <main>
    <div class="title">
      <h1>{heading}</h1>{links}
    </div>
    <article>
{START}
{content.strip()}
{END}
    </article>
    <nav class="turn" aria-label="上一頁和下一頁">
{chr(10).join(turn)}
    </nav>
  </main>
</div>

<footer class="end">
  <div class="frame">
    <a class="name" href="../index.html"><img src="../assets/dime-logo.svg" alt="">DIME 輸入法</a>
    <nav aria-label="頁尾">
      <a href="https://github.com/jrywu/DIME/issues">回報問題</a>
      <a href="https://github.com/jrywu/DIME">GitHub</a>
      <a href="license.html">授權</a>
    </nav>
  </div>
</footer>

</body>
</html>
"""


class Page(HTMLParser):
    def __init__(self, path):
        super().__init__()
        self.path, self.ids, self.links, self.pictures, self.problems = path, [], [], [], []
        raw = path.read_bytes()
        if not raw.startswith(b"\xef\xbb\xbf"):
            self.problems.append("no BOM")
        self.feed(raw.decode("utf-8-sig"))

    def handle_starttag(self, tag, values):
        values = dict(values)
        if "id" in values:
            self.ids.append(values["id"])
        if tag == "a":
            self.links.append(values.get("href", ""))
        if tag == "img" and "alt" not in values:
            self.problems.append(f"no alt: {values.get('src')}")
        for name in ("src", "srcset") if tag in ("img", "source", "script") else ("href",) if tag == "link" else ():
            if name in values:
                self.pictures.append((values[name], values.get("width"), values.get("height")))


def check():
    pages = {path: Page(path) for path in [SITE / "index.html", *sorted(MANUAL.glob("*.html"))]}
    count = 0
    for path, page in pages.items():
        for key in {key for key in page.ids if page.ids.count(key) > 1}:
            page.problems.append(f"the id occurs twice: {key}")
        for link in page.links:
            if re.match(r"https://|mailto:", link):
                continue
            file, _, key = link.partition("#")
            target = (path.parent / file).resolve() if file else path
            if target.suffix == ".txt" and target.exists():
                continue
            if target not in pages:
                page.problems.append(f"no page: {link}")
            elif key and key not in pages[target].ids:
                page.problems.append(f"no section: {link}")
        for source, width, height in page.pictures:
            file = path.parent / source
            if re.match(r"\w+:|//", source):
                page.problems.append(f"loads from a server: {source}")
            elif not file.exists():
                page.problems.append(f"no file: {source}")
            elif file.suffix == ".png" and (width or height):
                if Image.open(file).size != (int(width or 0), int(height or 0)):
                    page.problems.append(f"wrong size: {source} is {Image.open(file).size}")
        for problem in page.problems:
            print(f"{path.name}: {problem}")
        count += len(page.problems)
    used = {(path.parent / item[0]).resolve() for path, page in pages.items() for item in page.pictures}
    for file in sorted((SITE / "assets").rglob("*.*")):
        if file.resolve() not in used:
            print(f"not used: {file.relative_to(SITE)}")
    print(f"{len(pages)} pages, {count} problems")
    return count


if "--check" not in sys.argv:
    for path in sorted(MANUAL.glob("*.html")):
        old = path.read_text(encoding="utf-8-sig")
        if old.count(START) != 1 or old.count(END) != 1:
            raise SystemExit(f"{path.name}: the two content lines are missing")
        new = frame(path.stem, old.split(START)[1].split(END)[0])
        if new != old:
            path.write_text(new, encoding="utf-8-sig", newline="")
            print("written:", path.name)
sys.exit(1 if check() else 0)
