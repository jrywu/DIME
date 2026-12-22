"""Check the four Windows TRX files and compare them with VSTest discovery.

Run python scripts/verify_rust_baseline.py txt/results [--reference txt/baseline].
Use <platform>-<configuration>.trx and the matching -list.log from /ListTests.
"""

import argparse
from collections import Counter
from pathlib import Path
import re
import xml.etree.ElementTree as ET


def read_run(directory, name):
    report = ET.parse(directory / f"{name}.trx")
    raw = (directory / f"{name}-list.log").read_bytes()
    encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
    discovered = Counter(
        line.strip() for line in raw.decode(encoding).splitlines()
        if line.startswith("    ") and line.strip()
    )
    results = report.findall("./{*}Results/{*}UnitTestResult")
    methods = {
        test.attrib["id"]: test.find("{*}TestMethod").attrib
        for test in report.findall("./{*}TestDefinitions/{*}UnitTest")
    }
    identities = Counter()
    executed = Counter()
    errors = []
    for result in results:
        method = methods[result.attrib["testId"]]
        identity = (method["className"], method["name"])
        identities[identity] += 1
        executed[result.attrib["testName"]] += 1
        if result.attrib["outcome"] != "Passed":
            errors.append(f"{identity} {result.attrib['outcome']}")
        output = "".join(result.itertext())
        for line in output.splitlines():
            if re.search(r"\bskip(?:ped|ping)?\b|CreateDialogParam failed with error", line, re.I):
                errors.append(f"{identity} {line.strip()}")
    if not results or report.find("./{*}ResultSummary").get("outcome") not in ("Completed", "Passed"):
        errors.append("Missing or incomplete run")
    if discovered != executed:
        errors.append(f"Missing {discovered - executed}, extra {executed - discovered}")
    if len(methods) != len(results) or len(identities) != len(results):
        errors.append("Repeated or missing test identities")
    return identities, errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path)
    parser.add_argument("--reference", type=Path)
    parser.add_argument("--run", choices=["Win32-Debug", "Win32-Release", "x64-Debug", "x64-Release"])
    args = parser.parse_args()
    failed = False
    for platform in ("Win32", "x64"):
        for config in ("Debug", "Release"):
            name = f"{platform}-{config}"
            if args.run and args.run != name:
                continue
            tests, errors = read_run(args.results, name)
            if args.reference:
                reference, issues = read_run(args.reference, name)
                errors.extend(f"Reference {issue}" for issue in issues)
                if reference - tests:
                    errors.append(f"Missing baseline tests {reference - tests}")
            print(f"{name}  {len(tests)} identities  {len(errors)} problems")
            for error in errors:
                print(error)
            failed |= bool(errors)
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
