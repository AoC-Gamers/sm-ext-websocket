"""Fetch the exact build sources. Compiling and testing are offline operations."""
import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
LOCK = json.loads(Path(__file__).with_name("versions.json").read_text())


def checkout(path, project, revision):
    if not path.exists():
        path.mkdir(parents=True)
        subprocess.run(["git", "init", "--quiet", path], check=True)
    git = ["git", "-C", path]
    head = subprocess.run([*git, "rev-parse", "--verify", "HEAD"], capture_output=True, text=True)
    if head.stdout.strip() != revision:
        subprocess.run([*git, "fetch", "--depth=1", "https://github.com/alliedmodders/" + project, revision], check=True)
        subprocess.run([*git, "checkout", "--detach", revision], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdk", choices=LOCK["sourcemod"])
    args = parser.parse_args()
    deps = ROOT / ".deps"
    checkout(deps / "ambuild", "ambuild", LOCK["ambuild"])
    sdk = deps / args.sdk
    checkout(sdk, "sourcemod", LOCK["sourcemod"][args.sdk])
    subprocess.run(["git", "-C", sdk, "submodule", "update", "--init", "--depth", "1",
                    "public/amtl", "sourcepawn"], check=True)
    subprocess.run(["git", "-C", ROOT, "submodule", "update", "--init", "--recursive"], check=True)


if __name__ == "__main__":
    main()
