#!/usr/bin/env python3
"""Writes the bridge between RustDesk's interface layer and a C program.

    gen_bridge.py UPSTREAM/src/flutter_ffi.rs OUT.rs OUT.txt

Upstream generates `bridge_generated.rs` for Dart from the public functions of
`flutter_ffi.rs`. This does the same for C: every one of those functions can be
called by its name with its arguments as a JSON array, so a new version of
RustDesk needs no work here. The hand-written part is `bridge.rs`.
OUT.txt lists the functions, for the check of the names the interfaces call.
"""
import os
import re
import sys

# Taken by hand in bridge.rs, as they carry a stream.
BY_HAND = {"start_global_event_stream", "stop_global_event_stream", "session_start",
           "session_start_with_displays"}


def split_arguments(text):
    parts, depth, current = [], 0, ""
    for c in text:
        if c in "<([":
            depth += 1
        elif c in ">)]":
            depth -= 1
        if c == "," and depth == 0:
            parts.append(current)
            current = ""
        else:
            current += c
    parts.append(current)
    found = []
    for part in parts:
        part = re.sub(r"#\[.*?\]", "", re.sub(r"//.*", "", part)).strip()
        if part:
            name, kind = part.split(":", 1)
            found.append((name.strip(), kind.strip()))
    return found


def answer(kind, call):
    """The Rust expression that turns the result of a call into a JSON value."""
    if kind is None or kind == "()":
        return "{ %s; Ok(Value::Null) }" % call
    if kind.startswith("SyncReturn<"):
        inner = kind[len("SyncReturn<"):-1]
        return "{ %s.0; Ok(Value::Null) }" % call if inner == "()" else "value(%s.0)" % call
    if re.match(r"(hbb_common::anyhow::Result|ResultType)<", kind):
        return "match %s { Ok(v) => value(v), Err(e) => Err(e.to_string()) }" % call
    return "value(%s)" % call


def main(source, target, listing):
    text = open(source, encoding="utf-8").read()
    pattern = re.compile(r"^pub fn (\w+)\s*\((.*?)\)\s*(?:->\s*([^{]*?))?\s*\{", re.S | re.M)
    arms, names = [], []
    for name, arguments, kind in pattern.findall(text):
        if name in BY_HAND:
            continue
        kind = kind.strip() or None
        if kind == "Option<CursorShape>":
            continue
        takes = split_arguments(arguments)
        call = "ffi::%s(%s)" % (name, ", ".join("a.take(%d)?" % i for i in range(len(takes))))
        arms.append('        "%s" => %s,' % (name, answer(kind, call)))
        names.append("%s(%s)%s" % (name, ", ".join("%s: %s" % t for t in takes), " -> " + kind if kind else ""))
    if len(arms) < 200:
        sys.exit("gen_bridge: only %d functions found in %s" % (len(arms), source))
    here = os.path.dirname(os.path.abspath(__file__))
    bridge = open(os.path.join(here, "bridge.rs"), encoding="utf-8").read()
    out = bridge.replace("        // @FUNCTIONS@\n", "\n".join(arms) + "\n")
    if out == bridge:
        sys.exit("gen_bridge: bridge.rs has no @FUNCTIONS@ line")
    # Left alone when nothing changed, so that cargo does not build again.
    for path, content in ((target, out), (listing, "\n".join(names) + "\n")):
        if not os.path.exists(path) or open(path, encoding="utf-8").read() != content:
            open(path, "w", encoding="utf-8").write(content)
    print("gen_bridge: %d functions" % len(arms))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
