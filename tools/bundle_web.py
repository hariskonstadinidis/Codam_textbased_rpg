#!/usr/bin/env python3
"""Inline the emscripten output and the machine's pictures into the page shell.

emcc is told -sSINGLE_FILE=1, so codam.js already carries the wasm and the
embedded fonts as base64. Folding it into the shell gives one HTML file with no
external requests at all, which is what both `file://` and a strict CSP want.
"""
import base64
import os
import sys

ASSETS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets")


def text(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def picture(name):
    with open(os.path.join(ASSETS, name), "rb") as f:
        return "data:image/webp;base64," + base64.b64encode(f.read()).decode("ascii")


def main(shell_path, js_path, out_path):
    page = text(shell_path)
    parts = [
        ("__MACHINE__", picture("machine.webp")),
        ("__KEYS__", picture("machine-keys.webp")),
        ("__KEYMAP__", text(os.path.join(ASSETS, "machine-keys.json"))),
        ("/*__GAME_JS__*/", text(js_path)),  # last: nothing is replaced inside it
    ]
    for placeholder, content in parts:
        if page.count(placeholder) != 1:
            sys.exit("%s needs exactly one %s placeholder" % (shell_path, placeholder))
        page = page.replace(placeholder, content)
    with open(out_path, "w", encoding="utf-8") as f:
        f.write(page)
    print("%s  %.2f MB" % (out_path, len(page) / 1048576.0))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: bundle_web.py <shell.html> <codam.js> <out.html>")
    main(*sys.argv[1:])
