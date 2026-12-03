"""Build both SourceMod architectures using the prepared AMBuild and SDK."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=("linux", "windows"))
    parser.add_argument("sdk", choices=("sm1.12", "sm1.13"))
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    if not sys.platform.startswith({"linux": "linux", "windows": "win32"}[args.platform]):
        parser.error("Run the native build on the selected OS")
    build = ROOT / ".build" / args.platform / args.sdk
    build.mkdir(parents=True, exist_ok=True)
    receipt = build / "complete.json"
    receipt.unlink(missing_ok=True)
    deps = ROOT / ".deps"
    ambuild = deps / "ambuild"
    sdk = deps / args.sdk
    if not (sdk / "sourcepawn/include/sp_vm_api.h").is_file() or not (ambuild / "ambuild2/run.py").is_file():
        parser.error("Prepare dependencies with make deps-exts-" + args.platform)
    env = dict(os.environ, PYTHONPATH=str(ambuild),
               PATH=str(ambuild / "scripts") + os.pathsep + os.environ["PATH"])
    options = ["--enable-optimize", "--symbol-files", "--targets=x86,x64", "--sm-path=" + str(sdk)]
    if args.platform == "linux":
        options.append("--generate-compile-commands")
    subprocess.run([sys.executable, ROOT / "configure.py", *options], cwd=build, env=env, check=True)
    subprocess.run([sys.executable, "-c", "from ambuild2.run import cli_run; cli_run()", "-j", str(args.jobs)],
                   cwd=build, env=env, check=True)
    receipt.write_text(json.dumps({"platform": args.platform, "sdk": args.sdk}) + "\n")


if __name__ == "__main__":
    main()
