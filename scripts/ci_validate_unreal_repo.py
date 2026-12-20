#!/usr/bin/env python3
"""Static CI validator for uegame_mechanisms (Unreal 5.3 plugins, UHT rules, syntax, and repo hygiene)."""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
UNREAL_DIR = REPO_ROOT / "Unreal"

FORBIDDEN_EXTS = {".uasset", ".umap", ".dll", ".exe", ".pdb", ".lib", ".so", ".dylib"}
MAX_FILE_BYTES = 2 * 1024 * 1024

# Epic CitySample third-party plugins intentionally excluded from this code-only repo for licensing.
EXCLUDED_THIRD_PARTY_PLUGINS = {"CitySampleMassCrowd", "RuleProcessor", "Traffic"}

SECRET_PATTERNS = [
    ("AWS Access Key", re.compile(r"\bAKIA[0-9A-Z]{16}\b")),
    ("GitHub Token", re.compile(r"\b(?:ghp_[A-Za-z0-9]{36}|github_pat_[A-Za-z0-9_]{40,})\b")),
    ("Stripe Live Key", re.compile(r"\bsk_live_[A-Za-z0-9]{20,}\b")),
    ("PEM Private Key", re.compile(r"-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----")),
]


def strip_cpp_comments_only(src: str) -> str:
    """Strip C/C++ comments while preserving string literals (for #include inspection)."""
    out: list[str] = []
    i = 0
    n = len(src)
    while i < n:
        c = src[i]
        nxt = src[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            while i < n and src[i] != "\n":
                i += 1
        elif c == "/" and nxt == "*":
            i += 2
            while i + 1 < n and not (src[i] == "*" and src[i + 1] == "/"):
                if src[i] == "\n":
                    out.append("\n")
                i += 1
            i += 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def strip_cpp_comments_and_strings(src: str) -> str:
    """Replace comments and string/char literals with spaces while preserving line count."""
    out: list[str] = []
    i = 0
    n = len(src)
    while i < n:
        c = src[i]
        nxt = src[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            while i < n and src[i] != "\n":
                i += 1
        elif c == "/" and nxt == "*":
            i += 2
            while i + 1 < n and not (src[i] == "*" and src[i + 1] == "/"):
                if src[i] == "\n":
                    out.append("\n")
                i += 1
            i += 2
        elif c == '"':
            i += 1
            while i < n:
                if src[i] == "\\":
                    i += 2
                elif src[i] == '"':
                    i += 1
                    break
                else:
                    if src[i] == "\n":
                        out.append("\n")
                    i += 1
            out.append(" ")
        elif c == "'":
            i += 1
            while i < n:
                if src[i] == "\\":
                    i += 2
                elif src[i] == "'":
                    i += 1
                    break
                else:
                    i += 1
            out.append(" ")
        else:
            out.append(c)
            i += 1
    return "".join(out)


def check_balanced_delimiters(path: Path, clean: str, errors: list[str]) -> None:
    stack: list[tuple[str, int]] = []
    pairs = {")": "(", "}": "{", "]": "["}
    line = 1
    for ch in clean:
        if ch == "\n":
            line += 1
        elif ch in "({[":
            stack.append((ch, line))
        elif ch in ")}]":
            if not stack or stack[-1][0] != pairs[ch]:
                errors.append(f"Unmatched '{ch}' in {path.relative_to(REPO_ROOT)}:{line}")
                return
            stack.pop()
    if stack:
        ch, ln = stack[-1]
        errors.append(f"Unclosed '{ch}' in {path.relative_to(REPO_ROOT)}:{ln}")


def validate_uproject_and_plugins(errors: list[str], warnings: list[str]) -> dict[str, int]:
    stats = {"plugins": 0, "external_plugins": 0, "modules": 0}
    uproject = UNREAL_DIR / "amityhorror.uproject"
    if not uproject.is_file():
        errors.append("Missing Unreal/amityhorror.uproject")
        return stats

    proj_data = json.loads(uproject.read_text(encoding="utf-8-sig"))
    if proj_data.get("EngineAssociation") != "5.3":
        warnings.append(f"Unexpected EngineAssociation: {proj_data.get('EngineAssociation')}")

    plugin_roots = [
        (UNREAL_DIR / "Plugins", "plugins"),
        (UNREAL_DIR / "ExternalPlugins", "external_plugins"),
    ]
    found_plugin_names: set[str] = set()

    for root, stat_key in plugin_roots:
        if not root.is_dir():
            continue
        for uplugin in sorted(root.glob("*/*.uplugin")):
            stats[stat_key] += 1
            plugin_dir = uplugin.parent
            found_plugin_names.add(plugin_dir.name)
            try:
                data = json.loads(uplugin.read_text(encoding="utf-8-sig"))
            except Exception as exc:
                errors.append(f"Invalid JSON in {uplugin.relative_to(REPO_ROOT)}: {exc}")
                continue
            if "FileVersion" not in data or "Modules" not in data:
                errors.append(f"Missing FileVersion/Modules in {uplugin.relative_to(REPO_ROOT)}")
                continue
            for mod in data.get("Modules", []):
                mod_name = mod.get("Name")
                if not mod_name:
                    errors.append(f"Unnamed module in {uplugin.relative_to(REPO_ROOT)}")
                    continue
                stats["modules"] += 1
                build_cs = plugin_dir / "Source" / mod_name / f"{mod_name}.Build.cs"
                if not build_cs.is_file():
                    errors.append(
                        f"Missing Build.cs for module '{mod_name}' declared in {uplugin.relative_to(REPO_ROOT)}"
                    )

    for entry in proj_data.get("Plugins", []):
        name = entry.get("Name", "")
        if not entry.get("Enabled", False):
            continue
        if (name.startswith("Tricity") or name.startswith("GMADA")) and name not in found_plugin_names:
            errors.append(f"Enabled first-party plugin '{name}' in amityhorror.uproject missing from Unreal/Plugins/")
        if name in EXCLUDED_THIRD_PARTY_PLUGINS and (UNREAL_DIR / "Plugins" / name).exists():
            errors.append(f"Excluded third-party plugin '{name}' should not be committed to Unreal/Plugins/")

    return stats


def validate_cpp_and_uht(errors: list[str], warnings: list[str]) -> dict[str, int]:
    stats = {"headers": 0, "sources": 0, "rpc_checked": 0}
    cpp_files = sorted(list(UNREAL_DIR.rglob("*.h")) + list(UNREAL_DIR.rglob("*.cpp")))

    # Group source text per plugin/tree to verify RPC _Implementation definitions.
    tree_cpp_corpus: dict[Path, str] = {}
    for p in cpp_files:
        if p.suffix == ".cpp":
            key = p.parents[2] if len(p.parents) > 2 else p.parent
            tree_cpp_corpus[key] = tree_cpp_corpus.get(key, "") + "\n" + p.read_text(encoding="utf-8", errors="replace")

    uht_macro_re = re.compile(r"\b(?:UCLASS|USTRUCT|UINTERFACE)\s*\(")
    include_re = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.MULTILINE)
    rpc_decl_re = re.compile(
        r"UFUNCTION\s*\([^)]*\b(?:Server|Client|NetMulticast)\b[^)]*\)\s*(?:virtual\s+)?void\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(",
        re.MULTILINE,
    )

    for path in cpp_files:
        raw = path.read_text(encoding="utf-8", errors="replace")
        clean = strip_cpp_comments_and_strings(raw)
        check_balanced_delimiters(path, clean, errors)

        if path.suffix == ".h":
            stats["headers"] += 1
            no_comments = strip_cpp_comments_only(raw)
            includes = include_re.findall(no_comments)
            gen_includes = [inc for inc in includes if inc.endswith(".generated.h")]
            expected_gen = f"{path.stem}.generated.h"

            if uht_macro_re.search(clean):
                if expected_gen not in gen_includes:
                    errors.append(
                        f"UHT header {path.relative_to(REPO_ROOT)} declares UCLASS/USTRUCT/UINTERFACE without #include \"{expected_gen}\""
                    )
            if gen_includes:
                if includes[-1] != gen_includes[-1]:
                    errors.append(
                        f"UHT rule violation in {path.relative_to(REPO_ROOT)}: '{gen_includes[-1]}' must be the LAST #include (found '{includes[-1]}' after it)"
                    )

            # Check RPC _Implementation presence in same plugin/tree
            plugin_root = None
            for parent in path.parents:
                if parent.parent in (UNREAL_DIR / "Plugins", UNREAL_DIR / "ExternalPlugins") or parent == UNREAL_DIR / "GameMechanisms":
                    plugin_root = parent
                    break
            if plugin_root is not None:
                corpus_parts = [
                    f.read_text(encoding="utf-8", errors="replace")
                    for f in plugin_root.rglob("*.cpp")
                ]
                corpus = "\n".join(corpus_parts)
                for m in rpc_decl_re.finditer(clean):
                    fn_name = m.group(1)
                    stats["rpc_checked"] += 1
                    impl_pat = re.compile(rf"\b{re.escape(fn_name)}_Implementation\s*\(")
                    if not impl_pat.search(corpus) and not impl_pat.search(clean):
                        errors.append(
                            f"RPC '{fn_name}' in {path.relative_to(REPO_ROOT)} missing '{fn_name}_Implementation(...)' definition"
                        )
        else:
            stats["sources"] += 1

    return stats


def validate_repo_hygiene(errors: list[str]) -> dict[str, int]:
    stats = {"files_scanned": 0}
    for path in REPO_ROOT.rglob("*"):
        if ".git" in path.parts or not path.is_file():
            continue
        stats["files_scanned"] += 1
        rel = path.relative_to(REPO_ROOT)
        ext = path.suffix.lower()
        if ext in FORBIDDEN_EXTS:
            errors.append(f"Forbidden binary artifact committed: {rel}")
            continue
        size = path.stat().st_size
        if size > MAX_FILE_BYTES:
            errors.append(f"Oversized file (>2MB): {rel} ({size / (1024 * 1024):.2f} MB)")
        if ext in {".h", ".cpp", ".cs", ".ini", ".json", ".py", ".yml", ".yaml", ".md", ".uplugin", ".uproject"}:
            text = path.read_text(encoding="utf-8", errors="ignore")
            for label, pat in SECRET_PATTERNS:
                if pat.search(text):
                    errors.append(f"Potential secret ({label}) detected in {rel}")
    return stats


def main() -> int:
    errors: list[str] = []
    warnings: list[str] = []

    p_stats = validate_uproject_and_plugins(errors, warnings)
    c_stats = validate_cpp_and_uht(errors, warnings)
    h_stats = validate_repo_hygiene(errors)

    print("=== Tricity uegame_mechanisms CI Static & UHT Validator ===")
    print(f"First-party plugins : {p_stats['plugins']}")
    print(f"External plugins    : {p_stats['external_plugins']}")
    print(f"Declared modules    : {p_stats['modules']}")
    print(f"C++ headers/sources : {c_stats['headers']} .h / {c_stats['sources']} .cpp")
    print(f"RPCs verified       : {c_stats['rpc_checked']}")
    print(f"Total files scanned : {h_stats['files_scanned']}")
    print(f"Warnings            : {len(warnings)}")
    print(f"Errors              : {len(errors)}")

    for w in warnings:
        print(f"  [WARN] {w}")
    for e in errors:
        print(f"  [ERROR] {e}")

    if errors:
        return 1
    print("[PASS] All Unreal descriptor, UHT header/RPC, syntax balance, and hygiene checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
