#!/usr/bin/env python3
"""
Make TUTORIAL-reference-manual.pdf from TUTORIAL.md, in the style of the
other reference manuals (serif headings, sage-green code boxes).

Needs the Python package "markdown" and Google Chrome or Chromium.

Usage: python3 .claude/tools/generate_tutorial_pdf.py
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

import markdown

STYLE = """
@page { size: letter; margin: 0.9in 0.85in; }
* { box-sizing: border-box; }
html, body { -webkit-print-color-adjust: exact; print-color-adjust: exact; }
body { margin: 0; color: #3a423c; font: 13px/1.6 'Noto Sans', 'Liberation Sans', Arial, sans-serif; }
h1, h2, h3 { font-family: Georgia, 'Noto Serif', 'Liberation Serif', serif; color: #1a211c;
  line-height: 1.25; break-after: avoid; }
h1 { font-size: 30px; margin: 0 0 10px; }
h2 { font-size: 20px; margin: 30px 0 8px; padding-top: 14px; border-top: 1px solid #d9ded9; }
h3 { font-size: 15px; margin: 20px 0 6px; }
p, ul, ol { margin: 0 0 10px; }
a { color: #2e5940; }
code, pre { font-family: 'DejaVu Sans Mono', 'Liberation Mono', monospace; }
code { background: #dce6de; color: #2e5940; padding: 1px 4px; border-radius: 3px; font-size: 0.86em; }
pre { background: #eef2ec; border-radius: 4px; padding: 10px 14px; margin: 0 0 12px;
  font-size: 11px; line-height: 1.5; white-space: pre-wrap; break-inside: avoid; }
pre code { background: none; color: #1a211c; padding: 0; font-size: 1em; }
table { border-collapse: collapse; width: 100%; margin: 0 0 14px; font-size: 12px; }
th, td { text-align: left; vertical-align: top; padding: 5px 10px 5px 0; border-bottom: 1px solid #d9ded9; }
tr { break-inside: avoid; }
hr { border: 0; border-top: 1px solid #d9ded9; margin: 26px 0 12px; }
"""


def slug(text, separator):
    """The anchor that GitHub gives a heading."""
    text = re.sub(r'[^\w\- ]', '', text.lower())
    return text.replace(' ', separator)


def main():
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    source = os.path.join(root, 'TUTORIAL.md')
    target = os.path.join(root, 'TUTORIAL-reference-manual.pdf')
    chrome = next((path for path in map(shutil.which, (
        'google-chrome', 'chromium', 'chromium-browser')) if path), None)
    if chrome is None:
        sys.exit('Google Chrome or Chromium is needed.')

    with open(source, encoding='utf-8') as f:
        text = f.read()
    # GitHub starts a list without an empty line before it; this package does not.
    text = re.sub(r'(?m)^([^\n\-|].*)\n(- )', r'\1\n\n\2', text)
    # Links to other files lead nowhere from a PDF.
    text = re.sub(r'\[([^\]]+)\]\((?!#|https?:)[^)]+\)', r'\1', text)
    body = markdown.markdown(text, extensions=['tables', 'fenced_code', 'toc'],
                             extension_configs={'toc': {'slugify': slug}})
    # Tables without a heading row.
    body = re.sub(r'<thead>\s*<tr>\s*(<th[^>]*></th>\s*)+</tr>\s*</thead>', '', body)
    page = ('<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">'
            f'<title>Using Isearch</title><style>{STYLE}</style></head>'
            f'<body>{body}</body></html>')

    with tempfile.TemporaryDirectory() as folder:
        html = os.path.join(folder, 'tutorial.html')
        with open(html, 'w', encoding='utf-8') as f:
            f.write(page)
        subprocess.run([chrome, '--headless', '--disable-gpu',
                        f'--user-data-dir={folder}/profile',
                        '--no-pdf-header-footer', f'--print-to-pdf={target}',
                        'file://' + html], check=True, stderr=subprocess.DEVNULL)
    print(target)


if __name__ == '__main__':
    main()
