"""Select and publish Linux phone packages from one GitHub Actions run."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


def output(*args):
    return subprocess.check_output(args, text=True).strip()


def number(version):
    if not re.fullmatch(r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}", version):
        raise ValueError(f"Expected X.Y.Z in VERSION, got {version!r}")
    return tuple(map(int, version.split(".")))


def select_tag(ref, version, previous=None):
    current = number(version)
    tag = f"mobile-v{version}"
    if ref == "refs/heads/main":
        return tag if previous and current > number(previous) else ""
    if ref.startswith("refs/tags/mobile-v"):
        if ref != f"refs/tags/{tag}":
            raise ValueError(f"The tag must match VERSION ({tag})")
        return tag
    return ""


def plan(repo, ref, version):
    previous = None
    if ref == "refs/heads/main":
        before = os.environ["BEFORE"]
        if before != "0" * 40:
            # A single push can contain several commits.
            previous = output("gh", "api", "-H", "Accept: application/vnd.github.raw+json",
                              f"repos/{repo}/contents/VERSION?ref={before}")
    tag = select_tag(ref, version, previous)
    print(f"Release {tag} after all builds pass" if tag else "Build only")
    with open(os.environ["GITHUB_OUTPUT"], "a") as stream:
        print(f"tag={tag}", file=stream)


def packages(version):
    for system, arches, suffix in (
        ("debian", ("arm64", "amd64"), "_{v}_{arch}.deb"),
        ("alpine", ("aarch64", "x86_64"), "-{v}-r0.apk"),
        ("fedora", ("aarch64", "x86_64"), "-{v}-1.fc45.{arch}.rpm"),
        ("arch", ("x86_64",), "-{v}-1-{arch}.pkg.tar.zst"),
    ):
        for arch in arches:
            folder = f"rustdesk-mobile-{system}-{arch}"
            for ui in ("gtk", "qt"):
                name = f"rustdesk-mobile-{ui}" + suffix.format(v=version, arch=arch)
                asset = name[:-4] + f"-{arch}.apk" if system == "alpine" else name
                yield folder, name, asset
            if system == "debian":
                for name in ("install.sh", "install-over-ssh.sh"):
                    yield folder, name, name


def collect(version, source, dest):
    dest.mkdir()
    for folder, name, asset in packages(version):
        path = source / folder / name
        if not path.is_file() or path.is_symlink() or not path.stat().st_size:
            raise ValueError(f"Missing or invalid package file: {path}")
        target = dest / asset
        if target.exists():
            if target.read_bytes() != path.read_bytes():
                raise ValueError(f"Inconsistent copies of {asset}")
        else:
            shutil.copyfile(path, target)
    files = sorted(dest.iterdir())
    if len(files) != 16:
        raise ValueError("Expected 14 packages and two Debian installers")
    with (dest / "SHA256SUMS").open("w") as stream:
        for path in files:
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            print(f"{digest}  ./{path.name}", file=stream)


def publish(repo, ref, version):
    tag = os.environ["RELEASE_TAG"]
    sha = os.environ["GITHUB_SHA"]
    number(version)
    if tag != f"mobile-v{version}" or ref not in ("refs/heads/main", f"refs/tags/{tag}"):
        raise ValueError("Unexpected release ref or version")
    pages = json.loads(output("gh", "api", "--paginate", "--slurp",
                              f"repos/{repo}/releases?per_page=100"))
    releases = [item for page in pages for item in page]
    for item in releases:
        if item["tag_name"] in (tag, f"v{version}"):
            if item["draft"]:
                raise ValueError(f"Inspect the existing draft: {item['html_url']}")
            print(f"Already published: {item['html_url']}")
            return

    # Never move a tag, even when main advances during a build.
    refs = output("git", "ls-remote", "--tags", "origin", f"refs/tags/{tag}", f"refs/tags/{tag}^{{}}")
    targets = {name: oid for oid, name in (line.split() for line in refs.splitlines())}
    tag_ref = f"refs/tags/{tag}"
    target = targets.get(tag_ref + "^{}", targets.get(tag_ref))
    if target and target != sha:
        raise ValueError(f"{tag} points to a different commit")
    if ref == tag_ref and not target:
        raise ValueError(f"{tag} was deleted")

    dest = Path("release")
    collect(version, Path("in"), dest)
    notes = ("Choose GTK for Phosh and GNOME or Qt for Plasma Mobile. Install one package.\n\n"
             f"[FuriPhone · GTK ARM64](https://github.com/{repo}/releases/download/{tag}/"
             f"rustdesk-mobile-gtk_{version}_arm64.deb) · "
             f"[Installation](https://github.com/{repo}/blob/{tag}/README.md) · "
             f"[Español](https://github.com/{repo}/blob/{tag}/README.es.md)\n\n"
             "APK files are for Alpine Linux and postmarketOS. Verify downloads with SHA256SUMS.")
    args = ["--verify-tag"] if target else ["--target", sha]
    # A slower build of an older version must not take over /releases/latest.
    for item in releases:
        match = re.fullmatch(r"(?:mobile-)?v([0-9]+\.[0-9]+\.[0-9]+)", item["tag_name"])
        if match and not item["draft"] and not item["prerelease"] and number(match[1]) > number(version):
            args.append("--latest=false")
            break
    else:
        args.append("--latest=true")
    subprocess.run(["gh", "release", "create", tag, "--repo", repo, *args,
                    "--title", f"RustDesk Mobile {version}", "--notes", notes,
                    *sorted(dest.iterdir())], check=True)


if __name__ == "__main__":
    command = {"plan": plan, "publish": publish}[sys.argv[1]]
    command(os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_REF"],
            Path("VERSION").read_text().strip())
