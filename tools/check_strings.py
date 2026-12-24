#!/usr/bin/env python3
"""Checks that every text the program asks for exists.

    tools/check_strings.py UPSTREAM

The texts are the ones of RustDesk (UPSTREAM/src/lang/*.rs), found by their
English words; the few that this program adds are in src/core/Texts.cpp.
Exit status 1 when a text has no Spanish, which stands for every language.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')


def calls(text):
    """The string literals inside each call of tr(...)."""
    # "Continue with {" + name + "}" is looked up as "Continue with {}".
    text = re.sub(r'\{"\s*\+[^";]+\+\s*"\}', "{}", text)
    for m in re.finditer(r'\btr\(|\bapp\.t\(', text):
        depth, i = 1, m.end()
        while i < len(text) and depth:
            if text[i] == '"':
                i = LITERAL.match(text, i).end()
                continue
            depth += {"(": 1, ")": -1}.get(text[i], 0)
            i += 1
        body = text[m.end():i - 1]
        # Kept out of the way while the rest is looked at, as they may hold anything.
        found = LITERAL.findall(body)
        numbers = iter(range(len(found)))
        body = LITERAL.sub(lambda _: "@%d@" % next(numbers), body)
        # Not what a condition compares with: tr(x == "a" ? "This" : "That").
        body = re.sub(r"[!=]=\s*@\d+@", "", body)
        # Nor what is given to another function: tr(text(e, "reason")).
        body = re.sub(r"\w\([^()]*\)", "", body)
        for n in re.findall(r"@(\d+)@", body):
            yield found[int(n)]


def main(upstream):
    known = set()
    # A text that is the same in Spanish is left empty there.
    for name in ("es.rs", "template.rs"):
        known |= set(re.findall(r'\(\s*"((?:[^"\\]|\\.)*)"\s*,', (pathlib.Path(upstream) / "src/lang" / name).read_text("utf-8")))
    own = set(re.findall(r'\{"((?:[^"\\]|\\.)*)",\s*"', (ROOT / "src/core/Texts.cpp").read_text("utf-8")))
    missing, used = {}, set()
    for path in sorted((ROOT / "src").rglob("*")):
        if path.suffix not in (".cpp", ".h", ".qml") or path.name == "Texts.cpp":
            continue
        for key in calls(path.read_text("utf-8")):
            used.add(key)
            if key and key not in known and key not in own:
                missing.setdefault(key, path.relative_to(ROOT))
    for key, path in missing.items():
        print("no text %r, in %s" % (key, path))
    for key in sorted(own - used):
        print("not used: %r" % key)
    print("%d texts, %d of this program, %d missing" % (len(used), len(own), len(missing)))
    return 1 if missing else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
