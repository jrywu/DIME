"""Read the fixed copies of the texts that build_phrase_db.py uses.

Purpose: scripts/model_sources.json lists the link, date, license and SHA-256 of each source. This module checks and
reads the copies. The build does not use the network.
Use: python scripts/model_sources.py             check all copies in build/model-sources
     python scripts/model_sources.py --download  get the missing copies. A source that changed gives an error.
The agencies replace their files. So keep the fixed copies. The folder is not in git.
"""
from io import BytesIO, StringIO
from pathlib import Path
from urllib.request import Request, urlopen
from zipfile import ZipFile
import bz2
import csv
import hashlib
import html
import json
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
FOLDER = ROOT / "build/model-sources"
RUN = re.compile(r"[\u3400-\u4dbf\u4e00-\u9fff]+")
MANIFEST = {s["name"]: s for s in json.loads(Path(__file__).with_suffix(".json").read_text("utf-8"))["sources"]}


def han(text):
    return "".join(RUN.findall(text))


def digest(text):
    return int(hashlib.sha256(text.encode()).hexdigest(), 16)


def read(name):
    data = (FOLDER / name).read_bytes()
    if hashlib.sha256(data).hexdigest() != MANIFEST[name]["sha256"]:
        raise ValueError(f"{name}: the copy is different from scripts/model_sources.json")
    return data


def clean(text):
    # Block tags end a sentence. Other tags do not divide a word.
    text = html.unescape(html.unescape(text or ""))
    text = re.sub(r"(?s)<(style|script)\b.*?</\1>|<!--.*?-->", "\n", text)
    text = re.sub(r"(?i)</?(p|div|br|li|ul|ol|td|tr|th|table|h\d)\b[^>]*>", "\n", text)
    return re.sub(r"<[^<>]{0,2000}>", "", text)


def parse(data, fields):
    """Return one text for each different record, in the order of its hash."""
    text = data.decode("utf-8-sig", errors="replace").replace("\0", "")
    if text.lstrip().startswith(("[", "{")):
        rows = json.loads(text, strict=False)
    elif text.lstrip().startswith("<"):
        names = "|".join(map(re.escape, fields))
        found = re.findall(rf"(?s)<({names})>(.*?)</\1>", text)
        rows = [{key: re.sub(r"(?s)<!\[CDATA\[(.*?)\]\]>", r"\1", value)} for key, value in found]
    else:
        csv.field_size_limit(10**9)
        rows = list(csv.DictReader(StringIO(text, newline="")))
    found = {"\n".join(clean(row.get(f)) for f in fields) for row in rows}
    return sorted((t for t in found if len(han(t)) >= 10), key=digest)


def articles(name):
    return parse(read(name), MANIFEST[name]["fields"])


def moztw():
    with ZipFile(BytesIO(read("moztw"))) as archive:
        return sorted({line.strip() for name in archive.namelist() if "/zh-TW/" in name and name.endswith(".txt")
                       for line in archive.read(name).decode("utf-8-sig", errors="ignore").splitlines()})


def tatoeba(part="model"):
    """Return the sentences of one part: "test" is the first tenth in the order of the hash, "develop" is the second tenth.

    Only sentences with traditional characters stay. There is no conversion. The model never gets a sentence that has the
    same Chinese characters as a sentence of the other parts.
    """
    changed = dict(re.findall(r'^"?(.)"?\s+"?(.)"?\s*$', (ROOT / "installer/TCSC.cin").read_text("utf-16"), re.M))
    parts = {"test": [], "develop": [], "model": []}
    for line in sorted({row.split("\t")[2] for row in bz2.decompress(read("tatoeba")).decode().splitlines()}, key=digest):
        text = han(line)
        if any(changed.get(c, c) != c for c in text) and text.encode("cp950", "ignore").decode("cp950") == text:
            parts[("test", "develop", *["model"] * 8)[digest(line) * 10 >> 256]].append(line)
    if part != "model":
        return parts[part]
    others = {han(line) for name in ("test", "develop") for line in parts[name]}
    return [line for line in parts["model"] if han(line) not in others]


def novels():
    """Return story -> text of the two books. Each character is on its own line in the PDF files, because the text is vertical.

    The sixth story has text from another book. So it is not used. The pages with the names of the authors are not used.
    """
    stories, story = {}, None
    for name in ("novels_1", "novels_2"):
        path = FOLDER / f"{name}.txt"
        if not path.exists():
            read(name)
            subprocess.run(["pdftotext", "-raw", "-enc", "UTF-8", FOLDER / name, path], check=True)
        data = path.read_bytes().replace(b"\r\n", b"\n")
        if hashlib.sha256(data).hexdigest() != MANIFEST[name]["text_sha256"]:
            raise ValueError(f"{path.name}: the text is different from scripts/model_sources.json")
        for page in data.decode().split("\f"):
            page = re.sub(r"\s", "", page)
            if start := re.search("第([一二三四五六])篇：.*作者：", page):
                story = "novel_" + start[1]
            elif re.search("ISBN|全篇完本作品|︱故事章節", page):
                continue
            elif story and story != "novel_六":
                page = re.sub(r"法務部矯正署矯正機關收容人小說文藝創作合輯\d*|[^。！？」…]{0,20}︱(?:第.{1,3}[章亂]|故事大綱)\d*", "", page)
                stories[story] = stories.get(story, "") + page
    return stories


def news():
    return [s["name"] for s in MANIFEST.values() if s.get("fields")]


if __name__ == "__main__":
    FOLDER.mkdir(parents=True, exist_ok=True)
    for name, source in MANIFEST.items():
        path = FOLDER / name
        if not path.exists() and "--download" in sys.argv:
            request = Request(source["link"], headers={"User-Agent": "Mozilla/5.0"})
            with urlopen(request, timeout=300) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != source["sha256"]:
                raise SystemExit(f"{name}: the source changed. Use the fixed copy.")
            path.write_bytes(data)
        size = len(read(name))
        texts = articles(name) if source.get("fields") else []
        print(f"{name:20}{size:12,} bytes {len(texts):7,} texts {sum(len(han(t)) for t in texts):10,} characters")
