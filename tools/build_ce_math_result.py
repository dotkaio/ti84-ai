"""Build one stock TI-BASIC result page for the CE USB bench demo."""

import argparse
import re
from pathlib import Path

from tivars import TI_84PCE, TIProgram


def result_source(problem, answer, steps):
    rows = [(1, "PROBLEM"), (4, "ANSWER"), (7, "STEPS")]
    groups = ((2, problem, 2), (5, answer, 2), (8, steps, 2))
    for first_row, lines, limit in groups:
        if not 1 <= len(lines) <= limit:
            raise ValueError("Each section needs one or two lines")
        for offset, text in enumerate(lines):
            if not re.fullmatch(r"[A-Z0-9 +*/^=().,\[\]'-]{1,26}", text):
                raise ValueError(f"Unsupported character or line width in {text!r}")
            rows.append((first_row + offset, text))
    # Move the home-screen completion message below the nine result rows.
    advance = "Disp " + ",".join(['" "'] * 9)
    commands = [f'Output({row},1,"{text}")' for row, text in sorted(rows)]
    return "\n".join(["ClrHome", advance, *commands])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--name", required=True, help="New calculator program name")
    parser.add_argument("--output", type=Path, required=True, help="New .8xp file")
    parser.add_argument("--problem", action="append", required=True)
    parser.add_argument("--answer", action="append", required=True)
    parser.add_argument("--step", action="append", required=True)
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Z][A-Z0-9]{0,7}", args.name):
        parser.error("Program name must be one to eight uppercase letters or digits, starting with a letter")
    if args.output.suffix.lower() != ".8xp" or args.output.exists():
        parser.error("Output must be a new .8xp file")
    try:
        source = result_source(args.problem, args.answer, args.step)
    except ValueError as error:
        parser.error(str(error))
    program = TIProgram(name=args.name)
    program.load_string(source, model=TI_84PCE)
    program.save(str(args.output), model=TI_84PCE)
    print(program)


if __name__ == "__main__":
    main()
