#!/usr/bin/env python3
"""Sync published GitHub releases into docs/data/releases.json.

Usage:
  GH_TOKEN=... GH_REPO=shido275/tandem python3 .github/scripts/sync-release-notes.py
  python3 .github/scripts/sync-release-notes.py releases.json   # transform a local API dump
"""
import json
import os
import pathlib
import sys
import urllib.error
import urllib.request

OUT = pathlib.Path(os.environ.get("RELEASES_OUT", "docs/data/releases.json"))
DEFAULT_REPO = "shido275/tandem"


def fetch_releases(repo, token):
    api = os.environ.get("GITHUB_API_URL", "https://api.github.com").rstrip("/")
    headers = {
        "Accept": "application/vnd.github+json",
        "Authorization": "Bearer " + token,
        "User-Agent": "tandem-release-sync",
        "X-GitHub-Api-Version": "2022-11-28",
    }
    releases = []
    page = 1
    while True:
        url = f"{api}/repos/{repo}/releases?per_page=100&page={page}"
        request = urllib.request.Request(url, headers=headers)
        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                batch = json.load(response)
        except urllib.error.HTTPError as error:
            detail = error.read().decode("utf-8", "replace")[:300]
            raise SystemExit(f"GitHub API request failed ({error.code}): {detail}") from error
        if not isinstance(batch, list):
            raise SystemExit("Unexpected GitHub API response: expected a list of releases")
        releases.extend(batch)
        if len(batch) < 100:
            break
        page += 1
    return releases


def normalize(release, repo):
    tag = release.get("tag_name") or ""
    name = release.get("name") or tag or "Untitled release"
    body = release.get("body") or ""

    version = ""
    commit = ""
    if tag.startswith("v") and "-" in tag:
        base, suffix = tag[1:].rsplit("-", 1)
        if base:
            version = base
        if 6 <= len(suffix) <= 40 and all(c in "0123456789abcdefABCDEF" for c in suffix):
            commit = suffix

    assets = []
    for asset in release.get("assets") or []:
        asset_name = asset.get("name") or ""
        if not asset_name:
            continue
        assets.append(
            {
                "name": asset_name,
                "size": asset.get("size") or 0,
                "url": asset.get("browser_download_url")
                or f"https://github.com/{repo}/releases/download/{tag}/{asset_name}",
                "contentType": asset.get("content_type") or "",
            }
        )

    return {
        "tag": tag,
        "name": name,
        "version": version,
        "commit": commit,
        "published_at": release.get("published_at") or release.get("created_at") or "",
        "url": release.get("html_url") or f"https://github.com/{repo}/releases/tag/{tag}",
        "body": body,
        "assets": assets,
    }


def main():
    repo = os.environ.get("GH_REPO") or os.environ.get("GITHUB_REPOSITORY") or DEFAULT_REPO
    if len(sys.argv) > 1:
        with open(sys.argv[1], "r", encoding="utf-8") as handle:
            raw = json.load(handle)
    else:
        token = os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN")
        if not token:
            raise SystemExit("GH_TOKEN or GITHUB_TOKEN is required to fetch releases")
        raw = fetch_releases(repo, token)

    if not isinstance(raw, list):
        raise SystemExit("Release data must be a JSON list")

    published = [release for release in raw if not release.get("draft")]
    published.sort(
        key=lambda release: release.get("published_at") or release.get("created_at") or "",
        reverse=True,
    )

    data = {"releases": [normalize(release, repo) for release in published]}
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"Wrote {len(data['releases'])} release(s) to {OUT}")


if __name__ == "__main__":
    main()
