"""Collects the licences of the libmpv the Windows installer carries.

libmpv-2.dll is one file with mpv, FFmpeg and some eighty libraries linked in.
This reads the recipes it was built from (mpv-winbuild-cmake), follows them
from mpv to every library, and writes one text file per library, with its
source and its licence texts, into packaging/windows/licenses/libmpv.

Run it after moving to another libmpv release (vendor/README.md), with the
recipes' commit that release was built from:

  python packaging/windows/collect-libmpv-licenses.py bda10a2816ce9908d419b3f4b564227330457e76

Needs git and a network connection. It stops when a library has no licence.
"""

import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

RECIPES = "https://github.com/shinchiro/mpv-winbuild-cmake/archive/{commit}.tar.gz"
OUTPUT = Path(__file__).parent / "licenses" / "libmpv"

# In every library's root or its licence folder.
LICENSE_NAME = re.compile(r"(licen[cs]e|copying|copyright|notice|patents)", re.IGNORECASE)
LICENSE_FOLDERS = {"license", "licenses"}
NOT_TEXT = {".c", ".cfg", ".cmake", ".h", ".py", ".sh"}

# Data for a library that is collected under its own name.
WITHOUT_OWN_LICENSE = {"opus-dnn"}

# Libraries that state their licence at the top of a header only.
LICENSE_IN_HEADER = {
    "avisynth-headers": "avs_core/include/avisynth_c.h",
    "nvcodec-headers": "include/ffnvcodec/nvEncodeAPI.h",
}

# Linked in by the compiler, so no recipe names them.
TOOLCHAIN = {
    "libcxx": "https://raw.githubusercontent.com/llvm/llvm-project/main/libcxx/LICENSE.TXT",
    "mingw-w64": "https://raw.githubusercontent.com/mingw-w64/mingw-w64/master/"
    "COPYING.MinGW-w64-runtime/COPYING.MinGW-w64-runtime.txt",
}


def main() -> None:
    if len(sys.argv) != 2:
        sys.exit(__doc__)

    recipes = read_recipes(sys.argv[1])
    libraries = sorted(linked_libraries(recipes) - WITHOUT_OWN_LICENSE)

    shutil.rmtree(OUTPUT, ignore_errors=True)
    OUTPUT.mkdir(parents=True)
    with ThreadPoolExecutor(max_workers=10) as pool:
        list(pool.map(lambda name: collect(name, recipes[name]), libraries))
    for name, url in TOOLCHAIN.items():
        write(name, url, {"LICENSE": download(url)})

    print(f"{len(libraries) + len(TOOLCHAIN)} licence files in {OUTPUT}")


def read_recipes(commit: str) -> dict[str, str]:
    """The recipes by library name."""
    archive = read_archive(download(RECIPES.format(commit=commit)))
    return {
        Path(path).stem: data.decode()
        for path, data in archive.items()
        if path.startswith("packages/") and path.endswith(".cmake")
    }


def linked_libraries(recipes: dict[str, str]) -> set[str]:
    """mpv and everything its recipe depends on, however far down."""
    found: set[str] = set()
    waiting = ["mpv"]
    while waiting:
        name = waiting.pop()
        if name in found:
            continue
        found.add(name)
        waiting += dependencies(recipes[name])
    return found


def dependencies(recipe: str) -> list[str]:
    block = re.search(r"\bDEPENDS\b(.*?)\b(?:GIT_REPOSITORY|URL)\b", recipe, re.DOTALL)
    if not block:
        return []
    # FFmpeg's optional codecs are variables: `${ffmpeg_x265}` is `x265`.
    names = re.sub(r"\$\{ffmpeg_(\w+)\}", r"\1", block.group(1))
    return re.findall(r"[\w.+-]+", names)


def collect(name: str, recipe: str) -> None:
    repository = re.search(r"\bGIT_REPOSITORY\s+(\S+)", recipe)
    if repository:
        url = repository.group(1)
        branch = re.search(r"\bGIT_TAG\s+(?:origin/)?([\w.-]+)", recipe)
        texts = read_repository(name, url, branch.group(1) if branch else None)
    else:
        url = re.search(r"\bURL\s+(\S+)", recipe).group(1)
        archive = read_archive(download(url))
        texts = {path: archive[path] for path in filter(is_license, archive)}

    if not texts:
        raise RuntimeError(f"{name} has no licence file; look at {url}")
    write(name, url, texts)


def read_repository(name: str, url: str, branch: str | None) -> dict[str, bytes]:
    """The licence files at the newest commit, without fetching the rest."""
    environment = dict(os.environ, GIT_TERMINAL_PROMPT="0")

    def git(*arguments: str) -> bytes:
        return subprocess.run(["git", *arguments], check=True, capture_output=True, env=environment).stdout

    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as clone:
        options = ["--branch", branch] if branch else []
        git("clone", "--depth", "1", "--filter=blob:none", "--no-checkout", *options, url, clone)

        def show(path: str) -> bytes:
            return git("-C", clone, "show", f"HEAD:{path}")

        if name in LICENSE_IN_HEADER:
            path = LICENSE_IN_HEADER[name]
            return {path: opening_comment(show(path))}

        paths = git("-C", clone, "ls-tree", "-r", "--name-only", "HEAD").decode().splitlines()
        return {path: show(path) for path in filter(is_license, paths)}


def is_license(path: str) -> bool:
    *folders, file = path.split("/")
    if Path(file).suffix.lower() in NOT_TEXT:
        return False
    if len(folders) == 1:
        return folders[0].lower() in LICENSE_FOLDERS
    return not folders and LICENSE_NAME.match(file) is not None


def opening_comment(header: bytes) -> bytes:
    """A header's text up to its first line of code."""
    comment = []
    for line in header.splitlines():
        if line.startswith(b"#"):
            break
        comment.append(line)
    return b"\n".join(comment)


def read_archive(data: bytes) -> dict[str, bytes]:
    """A source archive's files, by their path inside its one top folder."""
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        return {
            member.name.split("/", 1)[1]: archive.extractfile(member).read()
            for member in archive.getmembers()
            if member.isfile() and "/" in member.name
        }


def download(url: str) -> bytes:
    with urllib.request.urlopen(url, timeout=120) as response:
        return response.read()


def write(name: str, url: str, texts: dict[str, bytes]) -> None:
    rule = "=" * 72
    sections = [f"{name}\n{url}"]
    for path in sorted(texts):
        text = texts[path].decode("utf-8", errors="replace").replace("\r\n", "\n").strip()
        sections.append(f"{rule}\n{path}\n{rule}\n\n{text}")
    (OUTPUT / f"{name}.txt").write_text("\n\n".join(sections) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
