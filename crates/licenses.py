"""Prints the licenses of all libraries that are part of the fragfx program, for the release archive."""
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main(targets):
    names = set()
    for target in targets:  # only what ends up in the program, without tools used for building it
        tree = subprocess.run(["cargo", "tree", "--locked", "--package", "fragfx", "--edges", "normal,no-proc-macro",
                               "--prefix", "none", "--format", "{p}", "--target", target],
                              cwd=ROOT, check=True, capture_output=True, text=True).stdout
        names |= {tuple(line.split()[:2]) for line in tree.splitlines()}
    metadata = json.loads(subprocess.run(["cargo", "metadata", "--locked", "--format-version", "1"], cwd=ROOT, check=True,
                                         capture_output=True, text=True).stdout)
    print("The fragfx program contains these libraries:")
    for package in sorted(metadata["packages"], key=lambda p: p["name"]):
        if package["source"] is None or (package["name"], "v" + package["version"]) not in names:
            continue
        folder = os.path.dirname(package["manifest_path"])
        files = sorted(f for f in os.listdir(folder) if f.upper().startswith(("LICENSE", "LICENCE", "COPYING", "NOTICE")))
        if not files:
            sys.exit(f"{package['name']} has no license file; add its text by hand")
        print(f"\n{'=' * 80}\n{package['name']} {package['version']} ({package['license']})\n{package['repository'] or ''}")
        for name in files:
            with open(os.path.join(folder, name), encoding="utf-8") as f:
                print(f"\n--- {name}\n\n{f.read().strip()}")


main(sys.argv[1:])
