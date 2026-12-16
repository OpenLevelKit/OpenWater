"""Verify a reviewed GitHub draft against the independent build record. Never run its contents."""
from hashlib import sha256
import json
import os
import re
import subprocess
import sys
import tempfile
from typing import NamedTuple

from openwater_version import (ARCHIVES, RECEIPT, ROOT, VERSION, WASM_ARCHIVES, WASM_RECEIPT,
                               WASM_VERSION, checksum_record)

REPO = "OpenLevelKit/OpenWater"


class Release(NamedTuple):
    version: str
    archives: dict
    receipt: str
    title: str
    notes: str

    @property
    def tag(self):
        return "v" + self.version


def notes(kind):
    return (ROOT / f".github/{kind}-release.md").read_text(encoding="utf-8").rstrip()


WINDOWS = Release(VERSION, ARCHIVES, RECEIPT, f"OpenWater {VERSION} for Unreal Engine 5.9", notes("windows"))
WASM = Release(WASM_VERSION, WASM_ARCHIVES, WASM_RECEIPT,
               f"WaterLab {WASM_VERSION} for WebGPU", notes("wasm"))
TARGETS = {"windows": WINDOWS, "wasm": WASM}


class Refused(Exception):
    pass


def api(path, *options):
    data = subprocess.check_output(["gh", "api", f"repos/{REPO}/{path}", *options],
                                   stderr=subprocess.DEVNULL, timeout=60)
    return json.loads(data)


def check_refs(commit, build):
    head = api("git/ref/heads/main")["object"]
    tag = api(f"git/ref/tags/{build.tag}")["object"]
    if tag["type"] == "tag":
        tag = api(f"git/tags/{tag['sha']}")["object"]
    if any(ref["type"] != "commit" or ref["sha"] != commit for ref in (head, tag)):
        raise Refused("Main, the release tag and the workflow must point to the same commit")


def inventory(release, build):
    if (release["draft"] is not True or release["prerelease"] is not True or
            release["tag_name"] != build.tag or release["name"] != build.title or
            release["body"].replace("\r\n", "\n").rstrip() != build.notes):
        raise Refused("Expected the reviewed prerelease draft and notes")
    assets = {asset["name"]: asset for asset in release["assets"]}
    if len(assets) != len(release["assets"]) or set(assets) != {*build.archives.values(), build.receipt}:
        raise Refused("Expected the exact named archives and their checksum file")
    for asset in assets.values():
        if (asset["state"] != "uploaded" or asset.get("label") or asset["size"] <= 0
                or type(asset["id"]) is not int or asset["id"] <= 0):
            raise Refused("Unexpected asset metadata or incomplete upload")
    return assets


def download_hash(asset):
    # Use the authenticated asset API for drafts. Never print temporary URLs or response bodies.
    with tempfile.TemporaryFile() as data:
        subprocess.run(["gh", "api", f"repos/{REPO}/releases/assets/{asset['id']}",
                        "-H", "Accept: application/octet-stream"], stdout=data,
                       stderr=subprocess.DEVNULL, check=True, timeout=300)
        if data.tell() != asset["size"]:
            raise Refused("Incomplete download")
        data.seek(0)
        result = sha256()
        for chunk in iter(lambda: data.read(1024 * 1024), b""):
            result.update(chunk)
        digest = result.hexdigest()
        if asset.get("digest") not in (None, f"sha256:{digest}"):
            raise Refused("Asset differs from GitHub's digest")
        return digest


def verify(assets, expected, build):
    # Reproduce the canonical checksum file. Replacing both the ZIPs and
    # the draft checksum file cannot change the independently supplied pin.
    if download_hash(assets[build.receipt]) != expected:
        raise Refused("Draft checksum file differs from the local record")
    record = checksum_record({kind: download_hash(assets[name]) for kind, name in build.archives.items()}, build.archives)
    if sha256(record).hexdigest() != expected:
        raise Refused("Downloaded archives differ from the local record")


def run(env, build):
    release_id = env["RELEASE_ID"]
    expected = env["CHECKSUMS_SHA256"].lower()
    commit = env["GITHUB_SHA"]
    if (env["GITHUB_REPOSITORY"] != REPO or env["GITHUB_REF"] != "refs/heads/main" or
            env["GITHUB_EVENT_NAME"] != "workflow_dispatch" or env["PUBLISH"] not in ("false", "true") or
            not re.fullmatch(r"[1-9][0-9]*", release_id) or not re.fullmatch(r"[0-9a-f]{64}", expected) or
            not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+-[A-Za-z0-9][A-Za-z0-9.-]*", build.version)):
        raise Refused("Invalid workflow context, prerelease version or inputs")
    check_refs(commit, build)
    path = f"releases/{release_id}"
    assets = inventory(api(path), build)
    verify(assets, expected, build)
    check_refs(commit, build)
    # Download counts can change while verification runs. Asset IDs, digests,
    # names, sizes and modification times must stay fixed.
    current = inventory(api(path), build)
    for name, asset in assets.items():
        if any(asset.get(key) != current[name].get(key) for key in ("id", "size", "digest", "updated_at")):
            raise Refused("Draft assets changed during verification")
    print(f"Verified {build.tag} and all {len(assets)} downloads against the local SHA-256 record")
    if env["PUBLISH"] == "false":
        print("Dry run complete. The draft remains private.")
        return
    result = api(path, "--method", "PATCH", "-F", "draft=false", "-F", "prerelease=true",
                 "-f", "make_latest=false")
    if result["draft"] or not result["prerelease"] or result["tag_name"] != build.tag:
        raise Refused("Unexpected publication response. Inspect the release before retrying")
    print(f"Published https://github.com/{REPO}/releases/tag/{build.tag}")


if __name__ == "__main__":
    try:
        if len(sys.argv) != 2 or sys.argv[1] not in TARGETS:
            raise Refused("Select windows or wasm")
        run(os.environ, TARGETS[sys.argv[1]])
    except Refused as error:
        sys.exit(str(error))
    except (KeyError, OSError, TypeError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(f"Publication check incomplete. Review the draft and workflow. {type(error).__name__}")
