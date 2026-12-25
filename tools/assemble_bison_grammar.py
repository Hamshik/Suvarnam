#!/usr/bin/env python3
"""Expand the project's small %include grammar-fragment convention for Bison."""

from pathlib import Path
import re
import sys


INCLUDE = re.compile(r'^\s*%include\s+"?([^"\s]+)"?\s*$')


def expand(path: Path, stack: tuple[Path, ...] = ()) -> str:
    path = path.resolve()
    if path in stack:
        chain = " -> ".join(str(p) for p in (*stack, path))
        raise ValueError(f"recursive grammar include: {chain}")

    output: list[str] = []
    for line in path.read_text().splitlines(keepends=True):
        match = INCLUDE.match(line.rstrip("\r\n"))
        if match:
            child = (path.parent / match.group(1)).resolve()
            output.append(f"/* begin {child.name} */\n")
            output.append(expand(child, (*stack, path)))
            output.append(f"\n/* end {child.name} */\n")
        else:
            output.append(line)
    return "".join(output)


if __name__ == "__main__":
    try:
        Path(sys.argv[2]).write_text(expand(Path(sys.argv[1])))
    except (OSError, ValueError, IndexError) as error:
        print(f"grammar assembly failed: {error}", file=sys.stderr)
        raise SystemExit(1)
