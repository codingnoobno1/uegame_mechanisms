"""Append one record to the shared, append-only change registry (doc 28): registry/change_registry.jsonl.
  python registry_log.py '<json object>'        (utc + agent are added when missing)
"""
import json
import os
import sys
import time

REG = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "design", "EvolvableOpenWorld", "registry", "change_registry.jsonl")


def append(rec):
    rec = dict({"utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), "agent": "claude_architecture"}, **rec)
    with open(REG, "a", encoding="utf-8") as f:
        f.write(json.dumps(rec, ensure_ascii=False) + "\n")
    return rec


if __name__ == "__main__":
    arg = sys.argv[1]
    rec = json.load(open(arg, encoding="utf-8-sig")) if os.path.exists(arg) else json.loads(arg)
    print(json.dumps(append(rec))[:300])
