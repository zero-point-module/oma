#!/usr/bin/env python3
"""Fail when shared Omay source acquires platform or domain dependencies."""

from __future__ import annotations

import argparse
import dataclasses
import pathlib
import re
import sys
from typing import Iterable, List


@dataclasses.dataclass(frozen=True)
class Violation:
    path: pathlib.Path
    line: int
    rule: str
    text: str


_INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
_PLATFORM_HEADER_RE = re.compile(
    r"(?:^|/)(?:SDL|esp|freertos|FreeRTOS|nimble|bluetooth|ble|nvs|"
    r"gpio|i2c|spi|board|protocol)(?:[._/-]|$)",
    re.IGNORECASE,
)
_PLATFORM_SYMBOL_RE = re.compile(
    r"\b(?:lv_init|lv_deinit|lv_tick_set_cb|lv_sdl_[A-Za-z0-9_]*|"
    r"lv_display_create|lv_indev_create|esp_[A-Za-z0-9_]*|"
    r"nvs_[A-Za-z0-9_]*|gpio_[A-Za-z0-9_]*|i2c_[A-Za-z0-9_]*|"
    r"spi_[A-Za-z0-9_]*|xTask[A-Za-z0-9_]*|vTask[A-Za-z0-9_]*)\b"
)
_DIRECT_ALLOCATION_RE = re.compile(
    r"\b(?:malloc|calloc|realloc|free|strdup)\s*\("
)
_PUBLIC_STRING_POINTER_RE = re.compile(
    r"\b(?:const\s+)?char\s*\*"
)


def _source_lines(path: pathlib.Path):
    return path.read_text(encoding="utf-8").splitlines()


def scan_files(paths: Iterable[pathlib.Path]) -> List[Violation]:
    violations: List[Violation] = []

    for path in sorted(pathlib.Path(item) for item in paths):
        in_block_comment = False
        for line_number, raw_line in enumerate(_source_lines(path), start=1):
            line = raw_line
            if in_block_comment:
                if "*/" in line:
                    line = line.split("*/", 1)[1]
                    in_block_comment = False
                else:
                    continue
            while "/*" in line:
                before, after = line.split("/*", 1)
                if "*/" in after:
                    after = after.split("*/", 1)[1]
                    line = before + " " + after
                else:
                    line = before
                    in_block_comment = True
                    break
            line = line.split("//", 1)[0]

            include = _INCLUDE_RE.match(line)
            if include and _PLATFORM_HEADER_RE.search(include.group(1)):
                violations.append(
                    Violation(path, line_number, "platform-header", raw_line.strip())
                )

            if _PLATFORM_SYMBOL_RE.search(line):
                violations.append(
                    Violation(
                        path,
                        line_number,
                        "lvgl-platform-lifecycle",
                        raw_line.strip(),
                    )
                )

            if _DIRECT_ALLOCATION_RE.search(line):
                violations.append(
                    Violation(path, line_number, "direct-allocation", raw_line.strip())
                )

            if "include" in path.parts and _PUBLIC_STRING_POINTER_RE.search(line):
                violations.append(
                    Violation(
                        path,
                        line_number,
                        "public-dynamic-string",
                        raw_line.strip(),
                    )
                )

    return violations


def scan_tree(root: pathlib.Path) -> List[Violation]:
    paths = []
    for directory_name in ("include", "src"):
        directory = root / directory_name
        if not directory.exists():
            continue
        for suffix in ("*.c", "*.h"):
            paths.extend(directory.rglob(suffix))
    return scan_files(paths)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--root",
        type=pathlib.Path,
        default=pathlib.Path(__file__).parents[1],
    )
    args = parser.parse_args(argv)

    violations = scan_tree(args.root.resolve())
    for violation in violations:
        try:
            display_path = violation.path.relative_to(args.root.resolve())
        except ValueError:
            display_path = violation.path
        print(
            f"{display_path}:{violation.line}: {violation.rule}: "
            f"{violation.text}"
        )
    return 1 if violations else 0


if __name__ == "__main__":
    sys.exit(main())
