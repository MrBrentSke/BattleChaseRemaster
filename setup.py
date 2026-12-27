#!/usr/bin/env python3
"""Gets everything this project builds on and puts our changed files in place.

    python setup.py

Downloads PSXRecomp and recomp-ui at the exact versions this remaster uses,
then copies the files from engine/ and ui/ over them. Safe to run again.
"""
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
PARTS = (
    # folder, public repo, exact version, our changed files
    ("psxrecomp", "https://github.com/mstan/psxrecomp.git",
     "9487bbbdd0a141235f10f10239ef9918309b54fc", "engine"),
    ("recomp-ui", "https://github.com/RetroPortingToolKit/recomp-ui.git",
     "e4bfff27115a29c7aa3b62625541ababa44d049b", "ui"),
)


def git(*args, cwd=ROOT):
    subprocess.run(["git", *args], cwd=cwd, check=True)


def main():
    if not shutil.which("git"):
        sys.exit("Git is missing. Get it from https://git-scm.com and try again.")
    for folder, url, commit, ours in PARTS:
        target = ROOT / folder
        if not (target / ".git").exists():
            git("clone", "--no-checkout", "-c", "core.autocrlf=false", url, folder)
        git("checkout", "--force", commit, cwd=target)
        git("submodule", "update", "--init", "--recursive", cwd=target)
        count = 0
        for source in sorted((ROOT / ours).rglob("*")):
            if source.is_file():
                destination = target / source.relative_to(ROOT / ours)
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, destination)
                count += 1
        print("%s ready at %s, with %d of our files." % (folder, commit[:9], count))


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit("This step failed: " + " ".join(map(str, error.cmd)))
