# SPDX-License-Identifier: GPL-3.0-or-later
"""Apply only the Tianmen Vulkan guard in a dedicated, clean GPU source pair."""
import argparse
from pathlib import Path
import subprocess

PATCH = Path(__file__).resolve().parents[1] / "tianmen" / "gpu" / "release_guard.diff"
TREES = {
    "reims-vgpu": "69df170bcbd59b3599bf7103b826138d010c8aab",
    "metal2vulkan": "a824e35e32803fb3f761f53f50d6e11566c9141b",
}


def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args]).strip()


def prepare(root, apply=False):
    for name, expected in TREES.items():
        repo = (root / name).resolve(strict=True)
        if Path(git(repo, "rev-parse", "--show-toplevel").decode()).resolve() != repo:
            raise ValueError(f"{name} is not a separate checkout")
        if git(repo, "rev-parse", "HEAD^{tree}").decode() != expected:
            raise ValueError(f"unexpected prepared source tree for {name}")
        if git(repo, "status", "--porcelain", "--untracked-files=normal"):
            raise ValueError(f"preserving local changes in {name}")
    target = root / "reims-vgpu"
    git(target, "apply", "--check", str(PATCH))
    if apply:
        git(target, "apply", str(PATCH))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="private copy of the two prepared GPU repositories")
    parser.add_argument("--apply", action="store_true", help="default is a dry run")
    args = parser.parse_args()
    prepare(args.root, args.apply)
