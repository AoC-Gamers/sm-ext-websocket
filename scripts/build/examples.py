"""Compile all upstream example consumers against the installed public layout."""
import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", required=True, type=Path)
parser.add_argument("--json-include", default="")
args = parser.parse_args()
compiler = args.compiler.resolve()
if not compiler.is_file():
    parser.error("Set SPCOMP to a SourcePawn compiler")
json_include = Path(args.json_include).resolve() if args.json_include else None
if json_include and not (json_include / "json.inc").is_file():
    parser.error("Set JSON_INCLUDE to the directory containing json.inc")

output = ROOT / ".build/examples"
output.mkdir(parents=True, exist_ok=True)
for source in sorted((ROOT / "tests/examples").glob("*.sp")):
    includes = [compiler.parent / "include", ROOT / "addons/sourcemod/scripting/include"]
    if "#include <json>" in source.read_text():
        if not json_include:
            continue
        includes.append(json_include)
    binary = output / (source.stem + ".smx")
    subprocess.run([compiler, source, *["-i" + str(path) for path in includes], "-o" + str(binary)], check=True)
