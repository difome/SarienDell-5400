"""Publish a tested setup ZIP, verify the download, then retire older setup tags."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
REPO = "difome/SarienDell-5400"
ASSET = "SarienDell-5400-Setup-x64.zip"


def run(*args):
    return subprocess.check_output(args, cwd=ROOT, text=True, encoding="utf-8").strip()


def version(tag):
    match = re.fullmatch(r"setup-v(\d+)\.(\d+)\.(\d+)", tag)
    if not match:
        raise ValueError(tag)
    return tuple(map(int, match.groups()))


def tags():
    return {ref.removeprefix("refs/tags/"): sha for sha, ref in
            (line.split() for line in run("git", "ls-remote", "--refs", "--tags", "origin").splitlines())}


def publish(tag, notes):
    target = version(tag)
    if run("git", "remote", "get-url", "origin") != f"https://github.com/{REPO}.git":
        raise RuntimeError("Check origin")
    if run("git", "status", "--porcelain"):
        raise RuntimeError("Commit all changes before publishing")
    head = run("git", "rev-parse", "HEAD")
    if run("git", "ls-remote", "origin", "refs/heads/main").split()[0] != head:
        raise RuntimeError("Push this commit to main first")
    if f"/download/{tag}/{ASSET}" not in (ROOT / "README.md").read_text(encoding="utf-8"):
        raise RuntimeError("Update the release links first")
    before = tags()
    old = {t: sha for t, sha in before.items() if re.fullmatch(r"setup-v\d+\.\d+\.\d+", t)}
    if any(version(t) >= target for t in old):
        raise RuntimeError("Choose a newer release version")
    archive = ROOT / "build/dist" / ASSET
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if old:
        run("git", "fetch", "origin", "--tags")
        refs = ["refs/tags/" + t for t in old]
        for t, sha in old.items():
            if run("git", "rev-parse", "refs/tags/" + t) != sha:
                raise RuntimeError("Tag changed during backup")
        backup = ROOT / "rollback" / f"before-{tag}.bundle"
        backup.parent.mkdir(exist_ok=True)
        if backup.exists():
            raise FileExistsError(backup)
        run("git", "bundle", "create", backup, *refs)
        run("git", "bundle", "verify", backup)
    body = notes.read_text(encoding="utf-8").strip() + f"\n\nSHA-256 `{digest}`"
    print(run("gh", "release", "create", tag, archive, "--repo", REPO, "--target", head,
              "--title", "SarienDell 5400 Setup " + tag[7:], "--notes", body, "--latest"))
    latest = json.loads(run("gh", "api", f"repos/{REPO}/releases/latest"))
    if latest["tag_name"] != tag or tags().get(tag) != head:
        raise RuntimeError("Latest release or commit mismatch. Old tags preserved.")
    with tempfile.TemporaryDirectory() as folder:
        run("gh", "release", "download", tag, "--repo", REPO, "--pattern", ASSET, "--dir", folder)
        if hashlib.sha256((Path(folder) / ASSET).read_bytes()).hexdigest() != digest:
            raise RuntimeError("Download mismatch. Old tags preserved.")
    print("Verified", tag, head, digest)
    if old:
        leases = [f"--force-with-lease=refs/tags/{t}:{sha}" for t, sha in old.items()]
        run("git", "push", "--atomic", *leases, "origin", *[":refs/tags/" + t for t in old])
        print("Retired", ", ".join(old))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag", help="setup-vX.Y.Z")
    parser.add_argument("notes", type=Path)
    args = parser.parse_args()
    publish(args.tag, args.notes)
