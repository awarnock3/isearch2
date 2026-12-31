#!/usr/bin/env python3
"""Tests the programs that make web pages: isrch_srch, isrch_html, isrch_fetch
and search_form. Presses the buttons of the result pages as a browser would, and
looks for HTML code from requests and documents that was not made harmless.

Usage: python3 Isearch-cgi/test_pages.py [folder of Isearch]
"""
import html
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.parse

ROOT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else
                       os.path.join(os.path.dirname(__file__), '..'))
CGI = os.path.join(ROOT, 'Isearch-cgi')
EVIL = '<script>alert(1)</script>'
failed = 0


def check(good, what, page=''):
    global failed
    print('  %s: %s' % ('PASS' if good else 'FAIL', what))
    if not good:
        failed += 1
        print(page[:1500])


def run(program, *arguments, **fields):
    """The answer of a program to a form with these fields."""
    body = urllib.parse.urlencode(fields)
    environment = dict(os.environ, REQUEST_METHOD='POST',
                       CONTENT_LENGTH=str(len(body)))
    return subprocess.run([os.path.join(CGI, program), DB] + list(arguments),
                          input=body.encode(), env=environment,
                          stdout=subprocess.PIPE).stdout.decode('utf-8', 'replace')


def button(page, name):
    """The fields that a browser sends for the button Next or Previous."""
    for form in re.findall('<FORM.*?</FORM>', page, re.S):
        if 'Retrieve ' + name in form:
            return {k: html.unescape(v) for k, v in
                    re.findall('NAME="([^"]*)" VALUE="([^"]*)"', form)}
    return None


def hits(page):
    return re.findall('Match Number:</b> ([0-9]+) of ([0-9]+)', page)


work = tempfile.mkdtemp()
DB = os.path.join(work, 'db')
os.mkdir(DB)
try:
    names = []
    for i in range(1, 8):
        names.append(os.path.join(work, 'p%d.html' % i))
        with open(names[-1], 'w') as f:
            f.write('<html><head><title>Page %d</title></head><body>rain wind %s'
                    '</body></html>' % (i, 'odd' if i % 2 else 'even storm'))
    mail = os.path.join(work, 'mail <b>.txt')
    with open(mail, 'w') as f:
        f.write('%s a "storm" & rain\n' % EVIL)
    for name, files in (('WEB', ['-t', 'HTML'] + names), ('TEXT', [mail])):
        subprocess.run([os.path.join(ROOT, 'bin', 'Iindex'), '-d',
                        os.path.join(DB, name)] + files, check=True,
                       stdout=subprocess.DEVNULL)

    for program in ('isrch_srch', 'isrch_html'):
        for what, count, fields in (
                ('a phrase', 7, {'SEARCH_TYPE': 'ADVANCED',
                                 'ISEARCH_TERM': '"rain wind"'}),
                ('all words', 4, {'TERM_1': 'rain odd', 'OPERATOR': 'AND'}),
                ('any word', 7, {'TERM_1': 'rain odd', 'OPERATOR': 'OR'}),
                ('Boolean', 3, {'SEARCH_TYPE': 'BOOLEAN', 'TERM_1': 'rain',
                                'TERM_2': 'odd', 'OPERATOR': 'ANDNOT'})):
            page = run(program, DATABASE='WEB', MAXHITS=2, **fields)
            seen = hits(page)
            while button(page, 'Next'):
                page = run(program, **button(page, 'Next'))
                seen += hits(page)
            check(seen == [(str(i), str(count)) for i in range(1, count + 1)],
                  '%s: next page, %s' % (program, what), str(seen))
            back = hits(page)
            while button(page, 'Previous'):
                page = run(program, **button(page, 'Previous'))
                back = hits(page) + back
            check(back == seen, '%s: page before, %s' % (program, what), str(back))

        page = run(program, DATABASE='TEXT', TERM_1='storm')
        check('Match Number' in page and EVIL not in page and '<b>.txt' not in page,
              program + ': code in a text file is harmless', page)
        for what, fields in (
                ('query', {'DATABASE': 'WEB', 'TERM_1': EVIL + ' rain'}),
                ('field', {'DATABASE': 'WEB', 'TERM_1': 'rain', 'FIELD_1': EVIL}),
                ('weight', {'DATABASE': 'WEB', 'TERM_1': 'rain', 'TERM_2': 'odd',
                            'WEIGHT_1': EVIL, 'SEARCH_TYPE': 'BOOLEAN'}),
                ('database', {'DATABASE': EVIL, 'TERM_1': 'rain'}),
                ('element set', {'DATABASE': 'WEB', 'TERM_1': 'rain',
                                 'ELEMENT_SET': EVIL, 'MAXHITS': 2}),
                ('folder', {'DATABASE': 'WEB', 'TERM_1': 'rain', 'MAXHITS': 2,
                            'CGI_BIN': '"' + EVIL}),
                ('unparseable query', {'DATABASE': 'WEB', 'SEARCH_TYPE': 'ADVANCED',
                                       'ISEARCH_TERM': EVIL + ' and )'})):
            page = run(program, **fields)
            check('</html>' in page.lower() or 'unparseable' in page,
                  '%s: an answer for code in the %s' % (program, what), page)
            check(EVIL not in page, '%s: code in the %s is harmless'
                  % (program, what), page)
        page = run(program, DATABASE='WEB', TERM_1='rain', MAXHITS=2,
                   CGI_BIN='/example.com')
        check('ACTION="//' not in page,
              program + ': a button does not lead to another server', page)
        page = run(program, DATABASE='WEB', TERM_1='rain', START='2147483647',
                   MAXHITS=1000)
        check('Total Retrieved:</i> 0<' in page,
              program + ': a page far after the last', page)

    page = run('isrch_srch', DATABASE='NONE', TERM_1='rain', OUTPUT='JSON')
    try:
        good = 'does not exist' in json.loads(page.split('\n\n', 1)[1])['error']
    except (ValueError, IndexError, KeyError):
        good = False
    check(good, 'isrch_srch: an error as JSON', page)
    page = run('isrch_srch', DATABASE='TEXT', TERM_1='storm', OUTPUT='JSON',
               ELEMENT_SET='F')
    check(EVIL in json.loads(page.split('\n\n', 1)[1])['results'][0]['headline'],
          'isrch_srch: JSON has the text as it is', page)

    page = run('isrch_fetch', 'TEXT', '10', 'F')
    check('storm' in page and EVIL not in page,
          'isrch_fetch: code in a text file is harmless', page)
    page = run('isrch_fetch', 'WEB', '10', 'F')
    check('<title>Page 1</title>' in page, 'isrch_fetch: HTML stays HTML', page)
    page = run('isrch_fetch', EVIL, '10', 'F')
    check(EVIL not in page, 'isrch_fetch: code in the database is harmless', page)
    page = run('search_form', EVIL)
    check(EVIL not in page, 'search_form: code in the database is harmless', page)

    # The scripts that Configure makes give each argument as it is.
    shutil.copy(os.path.join(CGI, 'Configure'), work)
    subprocess.run(['sh', './Configure', DB], cwd=work,
                   stdout=subprocess.DEVNULL, stdin=subprocess.DEVNULL)
    with open(os.path.join(work, 'isrch_fetch'), 'w') as f:
        f.write('#!/bin/sh\nprintf "[%s]" "$@"\n')
    os.chmod(os.path.join(work, 'isrch_fetch'), 0o755)
    page = subprocess.run([os.path.join(work, 'ifetch'), 'WEB', 'a b*', 'F'],
                          cwd=work, stdout=subprocess.PIPE).stdout.decode()
    check(page.endswith('[WEB][a b*][F]'), 'ifetch: a key with a space', page)
finally:
    shutil.rmtree(work)
print('%d failed' % failed)
sys.exit(1 if failed else 0)
