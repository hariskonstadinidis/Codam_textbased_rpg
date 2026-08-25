#!/usr/bin/env python3
"""Inline the emscripten output into the page shell.

emcc is told -sSINGLE_FILE=1, so codam.js already carries the wasm and the
embedded font as base64. Folding it into the shell gives one HTML file with no
external requests at all, which is what both `file://` and a strict CSP want.
"""
import sys

PLACEHOLDER = "/*__GAME_JS__*/"


def main(shell_path, js_path, out_path):
    with open(shell_path, encoding="utf-8") as f:
        shell = f.read()
    if PLACEHOLDER not in shell:
        sys.exit("%s has no %s placeholder" % (shell_path, PLACEHOLDER))
    with open(js_path, encoding="utf-8") as f:
        js = f.read()
    page = shell.replace(PLACEHOLDER, js)
    with open(out_path, "w", encoding="utf-8") as f:
        f.write(page)
    print("%s  %.2f MB" % (out_path, len(page) / 1048576.0))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: bundle_web.py <shell.html> <codam.js> <out.html>")
    main(*sys.argv[1:])
