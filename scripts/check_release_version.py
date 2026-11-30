#!/usr/bin/env python3
"""Validate release metadata against the prior commit before packaging."""

import argparse
import json
from pathlib import Path
import re
import subprocess


def version_parts(value):
    if not isinstance(value, str) or not re.fullmatch(r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}", value):
        raise ValueError("Expected a three-part numeric version in version.json")
    return tuple(map(int, value.split(".")))


def validate_version(current, previous=None):
    product = version_parts(current["product"])
    android_name = version_parts(current["androidName"])
    code = current["androidCode"]
    if type(code) is not int or code <= 0:
        raise ValueError("androidCode must be a positive integer")
    if previous is None:
        return False

    previous_code = previous["androidCode"]
    previous_name = version_parts(previous["androidName"])
    if code < previous_code or (android_name != previous_name and code == previous_code):
        raise ValueError("androidCode must increase when androidName changes and must never decrease")
    return product > version_parts(previous["product"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", default="", help="Commit containing the previous version.json")
    parser.add_argument("--draft-outputs", action="store_true", help="Print outputs for a new product draft")
    args = parser.parse_args()
    current = json.loads(Path("version.json").read_text(encoding="utf-8"))
    previous = None
    if args.base and any(char != "0" for char in args.base):
        commit = subprocess.check_output(
            ["git", "rev-parse", "--verify", "--end-of-options", args.base + "^{commit}"], text=True).strip()
        previous = json.loads(subprocess.check_output(["git", "show", f"{commit}:version.json"]))
    if validate_version(current, previous) and args.draft_outputs:
        print(f"tag=v{current['product']}")
        print(f"android_name={current['androidName']}")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from error
