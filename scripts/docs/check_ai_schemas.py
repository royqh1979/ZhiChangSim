#!/usr/bin/env python3

import json
import pathlib
import sys

from jsonschema import Draft202012Validator


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: check_ai_schemas.py <SOURCE_ROOT>")
    root = pathlib.Path(sys.argv[1]).resolve() / "src" / "ai" / "schemas"
    common = json.loads((root / "common.json").read_text(encoding="utf-8"))["$defs"]
    tools = json.loads((root / "tools.json").read_text(encoding="utf-8"))["tools"]
    errors = []
    example_count = 0
    for entry in tools:
        path = root / "tools" / entry["schema"]
        data = json.loads(path.read_text(encoding="utf-8"))
        for key in ("input", "output"):
            schema = dict(data[key])
            schema["$defs"] = common
            try:
                Draft202012Validator.check_schema(schema)
            except Exception as error:
                errors.append(f"{entry['name']} {key}: {error}")
        examples = data["input"].get("examples", [])
        if not examples:
            errors.append(f"{entry['name']}: missing input example")
        schema = dict(data["input"])
        schema["$defs"] = common
        validator = Draft202012Validator(schema)
        for example in examples:
            example_count += 1
            for error in validator.iter_errors(example):
                errors.append(f"{entry['name']} example: {error.message}")
    negative_cases = [
        ("zhichangsim.get_help", {}, "missing topicId"),
        ("zhichangsim.run_simulation", {"documentId": "doc_example", "randomSeed": -1}, "negative seed"),
        ("zhichangsim.edit_document", {
            "documentId": "doc_example",
            "change": {"type": "put_element", "element": {"kind": "unknown", "displayName": "Bad"}}
        }, "unknown element kind")
    ]
    by_name = {entry["name"]: entry for entry in tools}
    for name, value, label in negative_cases:
        data = json.loads((root / "tools" / by_name[name]["schema"]).read_text(encoding="utf-8"))
        schema = dict(data["input"])
        schema["$defs"] = common
        if not list(Draft202012Validator(schema).iter_errors(value)):
            errors.append(f"{name}: accepted invalid {label}")
    for error in errors:
        print(error, file=sys.stderr)
    if errors:
        raise SystemExit(1)
    print(f"tools={len(tools)} schemas={len(tools) * 2} examples={example_count} negatives={len(negative_cases)}")


if __name__ == "__main__":
    main()
