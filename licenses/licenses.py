"""Prints the licenses of everything by others in the fragfx program and the app, for the releases.

Usage: licenses.py TARGET... (Rust targets). The packages of the app must be installed (npm ci in app/).
Some packages come without their license text. It is then in this folder, under the name of their repository.
"""
import glob
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def run(*command, folder=ROOT):
    return subprocess.run(command, cwd=folder, check=True, capture_output=True, text=True).stdout


def rust(targets):
    names = set()
    for target in targets:  # only what ends up in the programs, without tools used for building them
        tree = run("cargo", "tree", "--locked", "--package", "fragfx", "--package", "fragfx-app", "--edges",
                   "normal,no-proc-macro", "--prefix", "none", "--format", "{p}", "--target", target)
        names |= {tuple(line.split()[:2]) for line in tree.splitlines() if line}
    for package in json.loads(run("cargo", "metadata", "--locked", "--format-version", "1"))["packages"]:
        if package["source"] and (package["name"], "v" + package["version"]) in names:
            yield package["name"], package["version"], package["license"], package["repository"] or "", \
                os.path.dirname(package["manifest_path"])
    yield "counter-strike-demo-parser", "0.5.0", "MIT", "https://github.com/yarikleto/counter-strike-demo-parser", \
        os.path.join(ROOT, "crates/fragfx-core/src")  # demo.rs has parts of it


def web():
    app = os.path.join(ROOT, "app")
    for folder in run("npm", "ls", "--omit=dev", "--all", "--parseable", folder=app).splitlines()[1:]:
        if "/@types/" in folder or folder.endswith("/csstype"):
            continue  # descriptions for the compiler, not part of the app
        with open(os.path.join(folder, "package.json"), encoding="utf-8") as f:
            package = json.load(f)
        repository = package.get("repository") or ""
        repository = repository.get("url", "") if isinstance(repository, dict) else repository
        yield package["name"], package["version"], package["license"], repository, folder
    yield "liquid-glass", "2107a38", "MIT", "https://github.com/bilalgursen/liquid-glass", os.path.join(ROOT, "ui/liquid-glass")


def main(targets):
    users = {}  # license text: the packages that have it
    print("FragFX contains these libraries. Their license texts follow the list.\n")
    for name, version, license_name, repository, folder in sorted([*rust(targets), *web()]):
        files = [f for f in glob.glob(folder + "/*")
                 if os.path.isfile(f) and os.path.basename(f).upper().startswith(("LICENSE", "LICENCE", "COPYING", "NOTICE"))]
        files = files or glob.glob(os.path.join(HERE, os.path.basename(repository) + ".txt"))
        if not files:
            sys.exit(f"{name} has no license file; add its text to {HERE}")
        print(f"{name} {version} ({license_name}) {repository}".rstrip())
        for file in sorted(files):
            with open(file, encoding="utf-8") as f:
                users.setdefault(f.read().strip(), []).append(name)
    for text, names in users.items():
        print(f"\n{'=' * 80}\n{', '.join(dict.fromkeys(names))}\n{'=' * 80}\n\n{text}")


main(sys.argv[1:])
