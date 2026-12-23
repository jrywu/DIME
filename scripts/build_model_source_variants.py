"""Build language models from different sources, to measure the need for UD Chinese-GSD.

Purpose: the script uses the steps of build_phrase_db.py and changes only the source texts.
Use: python scripts/build_model_source_variants.py [names]
The models and the sources are in build/model-tests, which is not in git. The script never writes installer/lime.db.
The script uses build_phrase_db.py of commit 056a58e, because the present builder does not use GSD.

  A   NAER, MozTW and GSD. This is the shipped model.
  B   NAER and MozTW.
  C   B and the news of the Ministry of Digital Affairs (CC0).
  D   C and a fixed part of the news of New Taipei City (Open Government Data License 1.0).
A name with "-held" excludes the MozTW test part. See held_out().
"""
from concurrent.futures import ProcessPoolExecutor
from io import BytesIO
from pathlib import Path
from zipfile import ZipFile
import csv
import hashlib
import html
import json
import os
import re
import sys
import subprocess
import types
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build/model-tests"
OLD = subprocess.run(["git", "show", "056a58e:scripts/build_phrase_db.py"], cwd=ROOT, capture_output=True, check=True).stdout
base = types.ModuleType("old_build_phrase_db")
base.__file__ = str(ROOT / "scripts/build_phrase_db.py")
exec(OLD.decode(), base.__dict__)
RUN = re.compile(r"[\u3400-\u4dbf\u4e00-\u9fff]+")
UD = base.UD
# The agencies update these files. The report gives the hashes of the measured copies.
NEWS = {
    "moda": "https://www-api.moda.gov.tw/OpenData/json/9",
    "ntpc": "https://data.ntpc.gov.tw/api/datasets/a862c802-13c7-4a67-a759-e99a1ec5e553/csv/file",
    "sinica": "https://file.apps.sinica.edu.tw/filepool/opendata/news_ch.json",
    "mofa": "https://www.mofa.gov.tw/OpenData.aspx?SN=EE2F7076AA496A86",
    "ey": "https://www.ey.gov.tw/NewOpenData/XML/154",
    "mac": "https://www.mac.gov.tw/big5/data/55229_%E5%A4%A7%E9%99%B8%E5%A7%94%E5%93%A1%E6%9C%83%E6%96%B0%E8%81%9E%E7%A8%BF.csv",
}
NTPC_CHARACTERS = 2_000_000


def fetch(name, url, checksum=None):
    WORK.mkdir(parents=True, exist_ok=True)
    path = WORK / name
    if not path.exists():
        with urlopen(url, timeout=300) as response:
            data = response.read()
        # Another process must not read a file that is not complete.
        part = path.with_name(f"{name}.{os.getpid()}")
        part.write_bytes(data)
        part.replace(path)
    data = path.read_bytes()
    if checksum and not hashlib.sha256(data).hexdigest().startswith(checksum):
        raise ValueError(f"{name} changed")
    return data


def han(text):
    return "".join(RUN.findall(text))


def digest(text):
    return int(hashlib.sha256(text.encode()).hexdigest(), 16)


def held_out(line):
    # Use only the Chinese characters. Two lines that differ only in punctuation stay on the same side.
    return digest(han(line)) % 5 == 0


def moztw():
    raw = fetch("moztw.zip", base.MOZ, "1ee335636a3b598554ff64900ac9b66d1567004b866118306e79f96fecbb44a8")
    with ZipFile(BytesIO(raw)) as archive:
        return sorted({line.strip() for name in archive.namelist() if "/zh-TW/" in name and name.endswith(".txt")
                       for line in archive.read(name).decode("utf-8-sig", errors="ignore").splitlines()})


def gsd(split):
    return fetch(f"gsd-{split}.conllu", UD.replace("train.", split + ".")).decode()


def articles(name):
    """Return the text of each different article, in the order of its hash."""
    text = fetch(name, NEWS[name]).decode("utf-8-sig")
    if name == "ntpc":
        csv.field_size_limit(10**9)
        found = [r["Content"] for r in csv.DictReader(text.replace("\0", "").splitlines(True))]
    elif name == "mac":
        found = [r["內文"] for r in csv.DictReader(text.splitlines(True))]
    elif name == "ey":
        found = re.findall(r"<內容>(.*?)</內容>", text, re.S)
    else:
        found = [r.get("網頁內容") or r.get("內容") or "" for r in json.loads(text, strict=False)]
    clean = {re.sub(r"<[^>]*>", "\n", html.unescape(html.unescape(item or ""))) for item in found}
    return sorted((c for c in clean if len(han(c)) >= 50), key=digest)


def sentences(kind, held):
    def generate(lexicon):
        for line in moztw():
            if not held or not held_out(line):
                for part in RUN.findall(line):
                    yield base.segment(part, lexicon)
        if kind == "A":
            for sentence in gsd("train").strip().split("\n\n"):
                yield [p[1] for line in sentence.splitlines() if (p := line.split("\t"))[0].isdigit()]
        extra = articles("moda") if kind in "CD" else []
        if kind == "D":
            size = 0
            for article in articles("ntpc"):
                if size >= NTPC_CHARACTERS:
                    break
                size += len(han(article))
                extra.append(article)
        for article in extra:
            for part in RUN.findall(article):
                yield base.segment(part, lexicon)
    return generate


def make(name):
    base.sentences = sentences(name[0], name.endswith("-held"))
    path = WORK / f"model-{name}.db"
    base.build(path)
    return name, hashlib.sha256(path.read_bytes()).hexdigest(), path.stat().st_size


if __name__ == "__main__":
    names = sys.argv[1:] or [k + h for k in "ABCD" for h in ("", "-held")]
    moztw()
    if any(n[0] == "A" for n in names):
        gsd("train")
    if any(n[0] in "CD" for n in names):
        articles("moda")
    if any(n[0] == "D" for n in names):
        fetch("ntpc", NEWS["ntpc"])
    with ProcessPoolExecutor(6) as pool:
        for result in pool.map(make, names):
            print(*result, flush=True)
    print("shipped", hashlib.sha256((base.ROOT / "installer/lime.db").read_bytes()).hexdigest())
