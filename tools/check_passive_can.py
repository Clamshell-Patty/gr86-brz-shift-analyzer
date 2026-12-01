#!/usr/bin/env python3
"""Conservative static policy check for production vehicle gateway source.

This is one safety layer, not proof by itself. Release builds also require
linked-symbol review and isolated electrical/no-ACK tests.
"""

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable


SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".ino"}


@dataclass(frozen=True)
class Rule:
    name: str
    pattern: re.Pattern[str]
    explanation: str


BANNED_RULES = (
    Rule(
        "arduino-can-dependency",
        re.compile(
            r"^\s*#\s*include\s*[<\"](?:CAN|ESP32SJA1000)\.h[>\"]",
            re.IGNORECASE | re.MULTILINE,
        ),
        "The vehicle gateway must use Espressif TWAI directly, not arduino-CAN.",
    ),
    Rule(
        "twai-transmit",
        re.compile(r"\btwai_transmit(?:_v2)?\s*\(", re.IGNORECASE),
        "TWAI transmit APIs are forbidden in vehicle gateway source.",
    ),
    Rule(
        "active-twai-mode",
        re.compile(r"\bTWAI_MODE_(?:NORMAL|NO_ACK)\b", re.IGNORECASE),
        "Vehicle gateway TWAI must be listen-only.",
    ),
    Rule(
        "nonzero-tx-queue",
        re.compile(r"\btx_queue_len\s*=\s*(?:[1-9][0-9]*)(?:[uUlL]*)\b"),
        "The vehicle gateway transmit queue must be zero.",
    ),
    Rule(
        "functional-obd-request",
        re.compile(r"\b0x0?7df\b", re.IGNORECASE),
        "Functional OBD request ID 0x7DF is forbidden.",
    ),
    Rule(
        "arduino-can-write",
        re.compile(r"\bCAN\s*\.\s*(?:write|beginPacket)\s*\(", re.IGNORECASE),
        "Arduino CAN transmit APIs are forbidden.",
    ),
    Rule(
        "mcp2515-send",
        re.compile(r"\bsendMsgBuf\s*\(", re.IGNORECASE),
        "MCP2515 transmit APIs are forbidden.",
    ),
    Rule(
        "generic-can-transmit",
        re.compile(r"\bcan_(?:transmit|send|write)\s*\(", re.IGNORECASE),
        "Generic CAN transmit APIs are forbidden.",
    ),
)

REQUIRED_RULES = (
    Rule(
        "listen-only-required",
        re.compile(r"\bTWAI_MODE_LISTEN_ONLY\b"),
        "Production gateway source must configure TWAI listen-only mode.",
    ),
    Rule(
        "zero-tx-queue-required",
        re.compile(r"\btx_queue_len\s*=\s*0(?:[uUlL]*)\b"),
        "Production gateway source must explicitly disable the transmit queue.",
    ),
)


def source_files(root: Path) -> list[Path]:
    if root.is_file():
        return [root] if root.suffix.lower() in SOURCE_SUFFIXES else []
    if not root.exists():
        return []
    return sorted(
        path
        for path in root.rglob("*")
        if path.is_file() and path.suffix.lower() in SOURCE_SUFFIXES
    )


def _line_number(text: str, start: int) -> int:
    return text.count("\n", 0, start) + 1


def scan_tree(root: Path, *, allow_empty: bool = False) -> list[str]:
    files = source_files(root)
    if not files:
        return [] if allow_empty else [f"No production source files found under {root}"]

    findings: list[str] = []
    combined_parts: list[str] = []

    for path in files:
        text = path.read_text(encoding="utf-8", errors="replace")
        combined_parts.append(text)
        for rule in BANNED_RULES:
            for match in rule.pattern.finditer(text):
                line = _line_number(text, match.start())
                findings.append(
                    f"{path}:{line}: {rule.name}: {rule.explanation}"
                )

    combined = "\n".join(combined_parts)
    for rule in REQUIRED_RULES:
        if not rule.pattern.search(combined):
            findings.append(f"{root}: {rule.name}: {rule.explanation}")

    return findings


def _print_findings(findings: Iterable[str]) -> None:
    for finding in findings:
        print(f"ERROR: {finding}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Check production gateway source for passive-CAN policy violations."
    )
    parser.add_argument(
        "--path",
        type=Path,
        default=Path("firmware/gateway"),
        help="Production gateway source root to inspect.",
    )
    parser.add_argument(
        "--allow-empty",
        action="store_true",
        help="Pass when the source root contains no supported source files.",
    )
    args = parser.parse_args(argv)

    findings = scan_tree(args.path, allow_empty=args.allow_empty)
    if findings:
        _print_findings(findings)
        print(f"Passive-CAN policy check failed with {len(findings)} finding(s).")
        return 1

    files = source_files(args.path)
    if files:
        print(f"Passive-CAN policy check passed for {len(files)} source file(s).")
    else:
        print("Passive-CAN policy check passed; no production source exists yet.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
