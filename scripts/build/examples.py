"""Compile all upstream example consumers against the installed public layout."""
import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", required=True, type=Path)
parser.add_argument("--json-include", required=True, type=Path)
args = parser.parse_args()
compiler = args.compiler.resolve()
if not compiler.is_file() or not (args.json_include / "json.inc").is_file():
    parser.error("Set SPCOMP to a SourcePawn compiler and JSON_INCLUDE to the directory containing json.inc")
output = ROOT / ".build/examples"
output.mkdir(parents=True, exist_ok=True)
for source in sorted((ROOT / "tests/examples").glob("*.sp")):
    subprocess.run([compiler, source, "-i" + str(compiler.parent / "include"),
                    "-i" + str(ROOT / "addons/sourcemod/scripting/include"),
                    "-i" + str(args.json_include.resolve()), "-o" + str(output / (source.stem + ".smx"))], check=True)
