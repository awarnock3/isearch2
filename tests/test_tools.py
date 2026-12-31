#!/usr/bin/env python3
"""Tests Iindex, Isearch, Iget, Iutil, zpresent and the web programs with files
and options that once gave a wrong result. Each one is described in
docs/BUG_CATALOG.md.

Usage: python3 tests/test_tools.py [folder of Isearch]
"""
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
failed = 0
number = 0


def check(good, what, seen=''):
    global failed
    print('  %s: %s' % ('PASS' if good else 'FAIL', what))
    if not good:
        failed += 1
        print(str(seen)[:600])


def run(program, *arguments, text=b'', **environment):
    """Runs a program. Gives its exit code and all that it wrote. One that does
    not end in time has the exit code 'endless'."""
    try:
        done = subprocess.run([os.path.join(ROOT, program)] +
                              [str(a) for a in arguments], input=text,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              env=dict(os.environ, **environment), timeout=60)
    except subprocess.TimeoutExpired:
        return 'endless', ''
    return done.returncode, done.stdout.decode('utf-8', 'replace')


def path(*names):
    return os.path.join(WORK, *names)


def write(name, content):
    os.makedirs(os.path.dirname(path(name)), exist_ok=True)
    with open(path(name), 'wb') as f:
        f.write(content if isinstance(content, bytes) else content.encode())
    return path(name)


def index(doctype, *files):
    """Makes a new database of these files, and gives its name."""
    global number
    number += 1
    db = path('db%d' % number)
    code, said = run('bin/Iindex', '-d', db, '-t', doctype, *files)
    if code != 0:
        print(code, said)
    return db


def search(db, *query, elements='B'):
    """The results of a search, or None if the answer is not JSON."""
    code, said = run('bin/Isearch', '-d', db, '-json', '-p', elements, *query)
    try:
        return json.loads(said)['results']
    except ValueError:
        return None


def hits(db, *query):
    found = search(db, *query)
    return None if found is None else len(found)


def show(db, *query, elements='F', syntax='SUTRS'):
    """The documents that a search finds, as text."""
    return run('bin/Isearch', '-d', db, '-q', '-t', '-p', elements, '-f', syntax,
               '-startdoc', 1, '-enddoc', 9, *query)


def pages(db):
    """How many documents a database has, and None without a database."""
    code, said = run('bin/Iutil', '-d', db, '-vi')
    found = re.search(r'Total number of documents: *([0-9]+)', said)
    return int(found.group(1)) if found else None


def web(program, *arguments, **fields):
    """The answer of a web program to a form."""
    body = urllib.parse.urlencode(fields)
    return run('Isearch-cgi/' + program, WORK, *arguments, text=body.encode(),
               REQUEST_METHOD='POST', CONTENT_LENGTH=str(len(body)))[1]


def marc(*fields):
    """A library record with these fields (number, text), in UTF-8."""
    directory, data = b'', b''
    for tag, text in fields:
        text = text.encode() + b'\x1e'
        directory += b'%s%04d%05d' % (tag.encode(), len(text), len(data))
        data += text
    start = 24 + len(directory) + 1
    return (b'%05dnam a22%05d a 4500' % (start + len(data) + 1, start) +
            directory + b'\x1e' + data + b'\x1d')


def html_and_xml():
    page = write('comment.html', '<html><head><!-- a line --->\n<title>Rowing'
                 '</title></head><body>x</body></html>')
    db = index('SGMLNORM', page)
    check(hits(db, 'title/rowing') == 1, 'SGMLNORM: a comment that ends with --->')
    page = write('comment2.html', '<html><head><!-- a --><title>Rowing</title>'
                 '</head><body>x</body></html>')
    db = index('SGMLNORM', page)
    check(hits(db, 'title/rowing') == 1, 'SGMLNORM: a tag directly after a comment')

    page = write('tag.html', "<html><head><title lang='fr'>Aviron</title>\n"
                 "<meta name='author' content='Zola'></head>x</html>")
    db = index('HTMLTAG', page)
    check(hits(db, 'title/aviron') == 1 and hits(db, 'title/lang') == 0,
          'HTMLTAG: the attributes of <title> are not in the title')
    check(hits(db, 'author/zola') == 1, 'HTMLTAG: <meta> in small letters')

    deep = write('deep.xml', '<a>' * 5000 + 'x' + '</a>' * 5000)
    flat = write('flat.xml', '<a>' * 900 + 'x' + '</a>' * 900)
    db = index('XMLNORM', deep, flat)
    check(pages(db) == 1, 'XMLNORM: a file with 5000 levels is left out')
    text = '{"name":"alpha"' + ',"x":{"y":1' * 5000 + '}' * 5001
    db = path('deepjson')
    code, said = run('bin/Iindex', '-d', db, '-t', 'JSON', write('deep.json', text))
    check('wrong JSON at byte' in said and hits(db, 'name/alpha') == 1,
          'JSON: only the first 1000 groups are read', said)


def mail():
    letters = b''
    for x, text in ((1, b'apple \0 pear'), (2, b'plum'), (3, b'cherry')):
        letters += (b'From a%d@b.org Fri Sep 30 21:15:05 1994\nFrom: a%d@b.org\n'
                    b'Subject: letter%d\n\n%s\n\n' % (x, x, x, text))
    db = index('MAILFOLDER', write('box', letters))
    found = search(db, 'cherry', elements='F')
    text = found[0]['brief'] if found else ''
    check(text.startswith('From a3@') and text.rstrip().endswith('cherry'),
          'MAILFOLDER: the letters after one with a zero byte', found)
    for doctype, line in (('MAILDIGEST', b'-' * 30), ('LISTDIGEST', b'=' * 73)):
        letters = (b'\n' + line + b'\n').join(
            b'Subject: letter%d\n\n%s\n' % (x, text) for x, text in
            ((1, b'apple \0 pear'), (2, b'plum'), (3, b'cherry')))
        db = index(doctype, write(doctype, letters))
        found = search(db, 'cherry', elements='F')
        check(found and found[0]['brief'].startswith('Subject: letter3'),
              doctype + ': the letters after one with a zero byte', found)


def lists():
    records = b''.join(b'UI  - %d\nTI  - title%d\nAB  - text \xff %d\n\n' % (x, x, x)
                       for x in range(1, 5))
    db = index('MEDLINE', write('list.med', records))
    check(pages(db) == 4, 'MEDLINE: the records after one with the byte 0xFF')

    for doctype, one, two in (('PARA', 'first day', 'second day'),
                              ('REFERBIB', '%A Hugo\n%T Days', '%A Zola\n%T Nights')):
        for name, end in (('LF', '\n'), ('CR LF', '\r\n')):
            text = (one + '\n\n' + two + '\n').replace('\n', end)
            db = index(doctype, write(doctype + str(len(end)), text))
            check(pages(db) == 2, '%s: lines that end with %s' % (doctype, name),
                  pages(db))
    db = index('PARA', write('letter.txt', 'I\n\nbegin here\n'))
    check(pages(db) == 2, 'PARA: a paragraph of one letter')


def one_line():
    line = write('one.txt', 'single line here')
    for doctype in ('FTP', 'EMACSINFO'):
        db = index(doctype, line)
        found = search(db, 'single', elements='F')
        check(found and 'single line' in found[0]['brief'],
              doctype + ': a file without the end of a line', found)

    picture = write('picture.bin', b'start \0 middle end')
    db = index('FILENAME', picture)
    code, said = show(db, 'picture')
    check('middle end' in said, 'FILENAME: a file with a zero byte', said)
    write('other.bin', 'x')
    write('other.bin.fn', 'my own notes')
    code, said = run('bin/Iindex', '-d', path('dbfn'), '-t', 'FILENAME',
                     path('other.bin'))
    with open(path('other.bin.fn')) as f:
        check(f.read() == 'my own notes',
              'FILENAME: a file of the user is not overwritten', said)


def patents():
    start = ('PATN\nWKU  050000017\nSRC  7\nAPN  1234567\nAPT  1\nAPD  19890203\n'
             'TTL  Stick with lamp\nISD  19910402\nNCL  3\nNFG  2\n')
    end = 'CLMS\nSTM  I claim:\nPAR  1. A walking stick.\nPAR  2. The unicorn.\n'
    for what, group, good in (
            ('a reissue without a code', 'REIS\nAPN  7654321\nAPD  19880101\n',
             lambda said: 'unicorn' in said),
            # The memory after a buffer was overwritten: needs a sanitizer build.
            ('a long number', 'UREF\nPNO  ' + '9' * 230 + '\nNAM  Smith\n',
             lambda said: 'unicorn' in said),
            ('a reference without a date', 'UREF\nPNO  9999051219\nNAM  Smith\n',
             lambda said: 'unicorn' in said and 'May' not in said)):
        db = index('USPAT', write('p%d.pat' % len(group), start + group + end))
        for syntax in ('SUTRS', 'HTML', 'TEXTHTML'):
            code, said = show(db, 'unicorn', syntax=syntax)
            check(code == 0 and good(said), 'USPAT: %s as %s' % (what, syntax),
                  (code, said[-600:]))
    db = index('USPAT', write('last.pat', start + 'ABST\nPAL  A quiet lantern.\n'))
    check(hits(db, 'abst/lantern') == 1, 'USPAT: the words of the last field')


def library():
    title = '10$aKöthen und Zürich :$bÜbersicht.'.replace('$', '\x1f')
    author = '1 $aMüller, Jürgen.'.replace('$', '\x1f')
    db = index('USMARC', write('one.mrc', marc(('001', '1'), ('100', author),
                                               ('245', title))))
    for syntax in ('SUTRS', 'HTML'):
        code, said = show(db, 'uebersicht or zurich', syntax=syntax)
        check('Müller, Jürgen' in said and 'Köthen' in said,
              'USMARC: letters with accents as ' + syntax, said)
    word = 'abcdefghij' * 30
    db = index('USMARC', write('long.mrc', marc(
        ('001', '1'), ('245', '10\x1fa' + word + ' storm.'))))
    code, said = show(db, 'storm')
    check(word in re.sub(r'\s+', '', said), 'USMARC: a word longer than a line', said)


    line = 'https://loc.gov/x'
    db = index('MARCDUMP', write('dump.txt', '001 1\n245 $a Rivers\n856 $u %s $z '
                                 'A map\n500 $a Last note\n' % line))
    code, said = show(db, 'rivers', syntax='HTML')
    check('<a href="%s">' % line in said.replace(' "', '"'),
          'MARCDUMP: a link without the other subfields', said)
    check('Last note' in said, 'MARCDUMP: the last line of a record', said)


def indexing():
    one, two = write('one.d', 'alpha storm'), write('two.d', 'beta storm')
    db = index('SIMPLE', one, two)
    code, said = run('bin/Iindex', '-d', db, path('typing-error'))
    check(code == 1 and hits(db, 'storm') == 2,
          'Iindex: a wrong file name does not empty the database', (code, said))
    code, said = run('bin/Iindex', '-d', path('dbwarn'), one, path('typing-error'))
    check(code == 0 and 'there is no file' in said and hits(path('dbwarn'), 'storm') == 1,
          'Iindex: names a file that is not there', (code, said))
    for option in (('-syn', path('typing-error')), ('-t', 'NOSUCH')):
        code, said = run('bin/Iindex', '-d', db, *option, one)
        check(code == 1 and hits(db, 'storm') == 2,
              'Iindex: a wrong %s changes nothing' % option[0], (code, said))

    # The process number is a part of the key of each document.
    db = path('dbkeys')
    files = [write('keys/%d' % x, 'word') for x in range(30)]
    run('bin/Iindex', '-d', db, *files)
    for x in range(3):
        run('bin/Iindex', '-d', db, '-a', *files)
    keys = re.findall(r'(?m)^\s*(?:Doc)?Key:? *([0-9]+)', run('bin/Iutil', '-d', db,
                                                             '-v')[1])
    check(len(keys) == len(set(keys)), 'Iindex -a: each key is there once')


def replacing():
    def two():
        for folder in ('old', 'new'):
            shutil.rmtree(path(folder), ignore_errors=True)
            os.mkdir(path(folder))
        run('bin/Iindex', '-d', path('old', 'news'), write('old.d', 'winter'))
        run('bin/Iindex', '-d', path('old', 'news.kept'), path('old.d'))
        run('bin/Iindex', '-d', path('new', 'fresh'), write('new.d', 'summer'))
        run('bin/Iindex', '-d', path('new', 'fresh.kept'), path('new.d'))

    two()
    code, said = run('bin/Iutil', '-d', path('new', 'fresh'), '-replace',
                     path('old', 'news'))
    check(code == 0 and hits(path('old', 'news'), 'summer') == 1 and
          hits(path('old', 'news'), 'winter') == 0,
          'Iutil -replace: a database with another name', (code, said))
    check(hits(path('old', 'news.kept'), 'winter') == 1 and
          hits(path('new', 'fresh.kept'), 'summer') == 1,
          'Iutil -replace: databases with a similar name stay')
    check(pages(path('new', 'fresh')) is None,
          'Iutil -replace: the source is not there twice')
    two()
    os.chmod(path('old'), 0o555)
    if os.geteuid() != 0:
        code, said = run('bin/Iutil', '-d', path('new', 'fresh'), '-replace',
                         path('old', 'news'))
        check(code == 1 and hits(path('old', 'news'), 'winter') == 1 and
              hits(path('new', 'fresh'), 'summer') == 1,
              'Iutil -replace: if it fails, both databases are as before',
              (code, said))
    os.chmod(path('old'), 0o755)


def other_tools():
    db = index('SIMPLE', write('A=1/x.d', 'alpha'), write('data/x.d', 'beta'),
               write('Data/x.d', 'gamma'))
    answers = ''.join(path(n) + '/\n' for n in ('m1', 'm2', 'm3')).encode()
    code, said = run('bin/Iutil', '-d', db, '-newpaths', text=answers)
    for x, (name, word) in enumerate((('A=1', 'alpha'), ('data', 'beta'),
                                      ('Data', 'gamma'))):
        os.rename(path(name), path('m%d' % (x + 1)))
    check([hits(db, w) for w in ('alpha', 'beta', 'gamma')] == [1, 1, 1] and
          all(w in show(db, w)[1] for w in ('alpha', 'beta', 'gamma')),
          'Iutil -newpaths: "=" and capital letters in a path', said)
    for option in (('-optimise',), ('-gt', 'NOSUCH'), ('-d',)):
        code, said = run('bin/Iutil', '-d', db, *option)
        check(code == 1, 'Iutil: %s is an error' % ' '.join(option), (code, said))

    db = index('ONELINE', write('lines', 'red one\nred two\nred three\n'))
    keys = [found['key'] for found in search(db, 'red')]
    os.mkdir(path('gils'))
    subprocess.run([os.path.join(ROOT, 'bin', 'Iutil'), '-d', db, '-gilsdocs'],
                   cwd=path('gils'), stdout=subprocess.DEVNULL)
    made = [name for _, _, names in os.walk(path('gils')) for name in names]
    check(len(made) == 3, 'Iutil -gilsdocs: three documents of one file', made)
    write('keylist', '\n'.join(keys) + '\n')
    code, said = run('bin/zpresent', '-d', db, '-l', path('keylist'), '-p', 'B',
                     '-f', 'XML')
    check(all('red ' + n in said for n in ('one', 'two', 'three')),
          'zpresent -l: one key on each line', said)
    code, said = run('bin/zpresent', '-d', path('nothing'), '-id', '1')
    check('<isearch:error_text>' in said, 'zpresent: the tags of an error', said)


def web_programs():
    os.mkdir(path('web'))
    words = ['longword%d' % x for x in range(40)]
    run('bin/Iindex', '-d', path('WEB'), *[write('web/%d' % x, word + ' all')
                                           for x, word in enumerate(words)])
    for program in ('isrch_srch', 'isrch_html'):
        for what, fields in (
                ('words', {'TERM_1': ' '.join(words), 'OPERATOR': 'OR'}),
                ('query', {'SEARCH_TYPE': 'ADVANCED',
                           'ISEARCH_TERM': ' or '.join(words)})):
            page = web(program, DATABASE='WEB', MAXHITS=5, **fields)
            check(' of 40' in page, '%s: 40 %s in one form' % (program, what), page)
    code, said = run('Isearch-cgi/isrch_api', WORK, REQUEST_METHOD='GET',
                     PATH_INFO='/api/v1/search', ISEARCH_DB_PATH=WORK,
                     QUERY_STRING=urllib.parse.urlencode(
                         {'database': 'WEB', 'q': ' or '.join(words)}))
    check('"matching_record_count":40,' in said, 'isrch_api: a query of 40 words',
          said)
    page = web('isrch_fetch', 'WEB', '999999999', 'F')
    check('There is no document 999999999' in page,
          'isrch_fetch: a document that is not there', page)
    run('bin/Iindex', '-d', path('MANY'), '-t', 'ONELINE',
        write('many', 'storm\n' * 1200))
    page = web('isrch_html', DATABASE='MANY', TERM_1='storm', MAXHITS=999999)
    check(page.count('Match Number') == 1000 and 'Retrieve Next' in page,
          'isrch_html: at most 1000 documents in one page')


WORK = tempfile.mkdtemp()
try:
    for test in (html_and_xml, mail, lists, one_line, patents, library, indexing,
                 replacing, other_tools, web_programs):
        try:
            test()
        except Exception as problem:		# go on with the other tests
            check(False, test.__name__, repr(problem))
finally:
    shutil.rmtree(WORK)
print('%d failed' % failed)
sys.exit(1 if failed else 0)
