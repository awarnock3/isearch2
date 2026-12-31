#!/usr/bin/env python3
"""Tests Iindex, Isearch, Iget, Iutil, zpresent and the web programs with files
and options that once gave a wrong result. Each one is described in
docs/BUG_CATALOG.md.

Usage: python3 tests/test_tools.py [folder of Isearch]
"""
import json
import os
import re
import resource
import shutil
import signal
import subprocess
import sys
import tempfile
import urllib.parse
import zipfile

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


def answer(program, *arguments, **environment):
    """Runs a program that writes JSON. Gives that, or None if it is none, and
    what was written on the standard error output."""
    done = subprocess.run([os.path.join(ROOT, program)] +
                          [str(a) for a in arguments], stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          env=dict(os.environ, **environment), timeout=60)
    text = done.stdout.decode('utf-8', 'replace')
    if 'REQUEST_METHOD' in environment:
        text = text.partition('\n\n')[2]		# after the HTTP header
    try:
        return json.loads(text), done.stderr.decode('utf-8', 'replace')
    except ValueError:
        return None, text


def path(*names):
    return os.path.join(WORK, *names)


def write(name, content):
    os.makedirs(os.path.dirname(path(name)), exist_ok=True)
    with open(path(name), 'wb') as f:
        f.write(content if isinstance(content, bytes) else content.encode())
    return path(name)


ENGINES = ('isearch', 'fts5')


def index(doctype, *files, engine='isearch'):
    """Makes a new database of these files, and gives its name."""
    global number
    number += 1
    db = path('db%d' % number)
    code, said = run('bin/Iindex', '-d', db, '-t', doctype, '-engine', engine,
                     *files)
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


def nested_tags():
    """An element inside another one of the same name."""
    text = ('<title>Trees</title><sec>birch <sec>maple</sec> cedar <sec>willow'
            '</sec> spruce</sec><p>outside</p>')
    items = ('<html><body><ul><li>fruit <ul><li>apples</li></ul> grown</li>'
             '<li>pears<br>plums</li></ul></body></html>')
    # Where one is not closed, the types go on as before.
    unclosed = '<title>Forest</title><sec>birch <sec>maple</sec><sec>cedar'
    for engine in ENGINES:
        for doctype in ('SGMLTAG', 'SGMLNORM'):
            db = index(doctype, write('nested.sgml', text), engine=engine)
            found = [w for w in ('birch', 'maple', 'cedar', 'willow', 'spruce')
                     if hits(db, 'sec/' + w) == 1]
            check(len(found) == 5 and hits(db, 'sec/outside') == 0,
                  '%s, %s: elements in an element of the same name' %
                  (doctype, engine), found)
            db = index(doctype, write('open.sgml', unclosed), engine=engine)
            check(hits(db, 'sec/birch') == 1 and hits(db, 'title/forest') == 1,
                  '%s, %s: an element that is not closed' % (doctype, engine))
        db = index('HTML', write('nested.html', items), engine=engine)
        found = [w for w in ('fruit', 'apples', 'grown', 'pears', 'plums')
                 if hits(db, 'li/' + w) == 1]
        check(len(found) == 5, 'HTML, %s: a list in a list' % engine, found)


def phrases():
    title = 'the national aeronautics and space administration'
    files = [write('phrase1', 'Report of %s today.' % title),
             write('phrase2', 'to be or not to be that is the question'),
             write('phrase3', 'word00 word01 word02 word03 word04 word05 word06'),
             write('phrase4', 'x' * 40 + 'one'), write('phrase5', 'x' * 40 + 'two')]
    for engine in ENGINES:
        db = index('SIMPLE', *files, engine=engine)
        for query, right in (
                ('"%s"' % title, 1),
                ('"%s"' % title.replace('space', 'spice'), 0),
                ('"to be or not to be that is the question"', 1),
                ('"to be or not to be that is the answer"', 0),
                ('"word00 word01 word02 word03 word04 word05 word06"', 1),
                ('x' * 40 + 'one', 1), ('x' * 40 + 'none', 0)):
            seen = hits(db, query)
            check(seen == right, '%s: %s' % (engine, query), seen)
        start = 'word00 word01 word02 word03 word04 word05 '
        db = index('SIMPLE', write('long1', start + 'word06\n'),
                   write('long2', start + 'other\n'), write('long3', 'nothere\n'),
                   engine=engine)
        seen = hits(db, '"%snothere"' % start)
        check(seen == 0, '%s: only the end of a long phrase is different' % engine,
              seen)
        # The index is sorted by 32 bytes.
        db = index('SIMPLE', write('size1', 'x' * 32), write('size2', 'x' * 40),
                   write('size3', start[:28] + 'word'),
                   write('size4', start[:28] + 'wordy'), engine=engine)
        for query, right in (('x' * 31, 0), ('x' * 32, 1), ('x' * 33, 0),
                             ('x' * 40, 1), ('x' * 32 + '*', 2), ('x' * 31 + '*', 2),
                             ('"%sword"' % start[:28], 1),
                             ('"%sword*"' % start[:28], 2)):
            seen = hits(db, query)
            check(seen == right, '%s: about 32 bytes: %s' % (engine, query), seen)
        db = index('CSV', write('field.csv', 'name,text\nriver,bank of the sea\n'
                                'river bank,none\n'), engine=engine)
        seen = hits(db, 'name/"river bank"')
        check(seen == 1, '%s: a phrase that goes past the end of the field' %
              engine, seen)


def index_files():
    """What Iindex and Iutil write."""
    for engine in ENGINES:
        db = index('ONELINE', write('blank', '\nred storm\nblue sky\n'),
                   engine=engine)
        check(hits(db, 'storm') == 1, '%s: a file that begins with a blank line' %
              engine, hits(db, 'storm'))

        # The last field of note1 is empty.
        db = index('COLONDOC', write('note1', 'Title: birch\nNote:'),
                   write('note2', 'Title: maple\nNote: willow\n'),
                   write('note3', 'Title: cedar\nNote: spruce\n'), engine=engine)
        key = search(db, 'title/maple')[0]['key']
        run('bin/Iutil', '-d', db, '-del', key)
        code, said = run('bin/Iutil', '-d', db, '-c')
        again, more = run('bin/Iutil', '-d', db, '-c')
        check(code == 0 and again == 0 and hits(db, 'note/spruce') == 1 and
              hits(db, 'note/willow') == 0,
              '%s: deleting the document after one with an empty field' % engine,
              said + more)

        files = [write('soif%d' % x, '@FILE { \ntitle{0}:\t\nbody{6}:\tfindme\n}\n')
                 for x in range(2)]
        db = index('SOIF', *files, engine=engine)
        code, said = run('bin/Isearch', '-d', db, '-q', '-t', 'title/findme')
        run('bin/Iutil', '-d', db, '-del', search(db, 'findme')[0]['key'])
        again, more = run('bin/Iutil', '-d', db, '-c')
        check('damaged' not in said and again == 0 and hits(db, 'findme') == 1,
              '%s: a field that never has any text' % engine, said + more)

        # Several objects. One has "}" and "@FILE { x" in a value, one is damaged.
        objects = ['@FILE { http://a/%s\ntitle{%d}:\t%s\nbody{%d}:\t%s\n}\n' %
                   (title, len(title), title, len(body), body)
                   for title, body in (('birch', 'snow'), ('maple', '}\n@FILE { x\nwind'),
                                       ('cedar', 'rain'), ('hazel', 'fog'))]
        objects[2] = objects[2].replace('body{4}', 'body{9999}')
        db = index('SOIF', write('many.soif', '\n'.join(objects) + '\n\n'),
                   engine=engine)
        found = [hits(db, q) for q in ('http', 'title/birch', 'title/maple', 'body/wind',
                                       'title/cedar', 'rain', 'body/rain', 'title/hazel',
                                       'url/hazel', 'body/fog')]
        check(found == [4, 1, 1, 1, 1, 1, 0, 1, 1, 1],
              '%s: a SOIF file with several objects' % engine, found)
        code, said = show(db, 'title/birch', elements='F')
        check('snow' in said and 'maple' not in said,
              '%s: one SOIF object is shown, not all' % engine, said)

    trees = write('trees', ''.join('walnut %d\n' % x for x in range(3000)))
    for engine in ENGINES:
        db = index('ONELINE', trees, engine=engine)
        for size in (os.path.getsize(db + '.mdb') - 2000, 1, 0):
            os.truncate(db + '.mdb', size)
            code, said = run('bin/Isearch', '-d', db, '-q', '-json', 'walnut')
            check(code == 1 and 'is damaged' in said,
                  '%s: only %d bytes of the list of documents' % (engine, size), said)
        code, said = run('bin/Iindex', '-d', db, '-engine', engine, '-t', 'ONELINE',
                         trees)
        check(code == 0 and hits(db, 'walnut') == 3000,
              '%s: indexing again makes the database whole' % engine, said)

    # Files that end between two entries, as after a copy that was cut off.
    pets = [write('pet%d.sgml' % x, '<doc><name>zebra n%d</name><size>small</size></doc>'
                  % x) for x in range(500)]
    for engine in ENGINES:
        db = index('SGMLTAG', *pets[:400], engine=engine)
        run('bin/Iindex', '-d', db, '-a', '-t', 'SGMLTAG', *pets[400:])
        check(hits(db, 'zebra') == 500, '%s: adding documents keeps the sizes of the '
              'files up to date' % engine)
        for ending in ['001', 'num'] + ['inx.1', 'inx.2'] * (engine == 'isearch'):
            name = db + '.' + ending
            with open(name, 'rb') as f:
                whole = f.read()
            for size in (len(whole) // 32 * 16, 0):
                os.truncate(name, size)
                code, said = run('bin/Isearch', '-d', db, '-q', '-json', 'zebra')
                check(code == 1 and 'is damaged' in said, '%s: only %d bytes of .%s' %
                      (engine, size, ending), said)
                for change in (['Iindex', '-a', pets[0]], ['Iutil', '-c'],
                               ['Iindex', '-update', '-t', 'SGMLTAG', pets[0]]):
                    code, said = run('bin/' + change[0], '-d', db, *change[1:])
                    check(code == 1 and 'is damaged' in said and
                          os.path.getsize(name) == size,
                          '%s: %s leaves a database with %d bytes of .%s as it is' %
                          (engine, ' '.join(change[:2]), size, ending), said)
            write(name, whole)
        for change in (['-optimize'], ['-inplace', '-c']):
            run('bin/Iutil', '-d', db, '-del', search(db, 'zebra')[0]['key'])
            code, said = run('bin/Iutil', '-d', db, *change)
            check(code == 0 and hits(db, 'zebra') == (499 if '-c' not in change else 498),
                  '%s: a search after Iutil %s' % (engine, ' '.join(change)), said)
        good = index('ONELINE', trees, engine=engine)
        shutil.copy(db + '.001', path('whole'))
        os.truncate(db + '.001', 16)
        code, said = run('bin/Iutil', '-d', db, '-replace', good)
        check(code == 1 and hits(good, 'walnut') == 3000,
              '%s: a damaged database does not replace a good one' % engine, said)
        shutil.copy(path('whole'), db + '.001')
        # A database that has no sizes, from a version before this.
        os.truncate(db + '.sta', 4)
        check(hits(db, 'zebra') == 498, '%s: an older database' % engine)
        os.truncate(db + '.001', 16)
        code, said = run('bin/Iindex', '-d', db, '-engine', engine, '-t', 'SGMLTAG',
                         *pets)
        check(code == 0 and hits(db, 'zebra') == 500,
              '%s: indexing again after a file was cut off' % engine, said)

    # A book whose files say that they are 300 MB together, each less than 256 MB.
    # That must not even be tried.
    book = path('large.epub')
    with zipfile.ZipFile(book, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('META-INF/container.xml',
                   '<container><rootfile full-path="c.opf"/></container>')
        z.writestr('META-INF/encryption.xml', '<encryption/>')
        z.writestr('c.opf', '<package><metadata><title>Atlas</title></metadata><manifest>'
                   '<item id="a" href="a.xhtml" media-type="application/xhtml+xml"/>'
                   '<item id="b" href="b.xhtml" media-type="application/xhtml+xml"/>'
                   '</manifest><spine><itemref idref="a"/><itemref idref="b"/></spine>'
                   '</package>')
        z.writestr('a.xhtml', '<html><body><p>pelican</p></body></html>')
        z.writestr('b.xhtml', '<html><body><p>ostrich</p></body></html>')
    with open(book, 'rb') as f:
        data = bytearray(f.read())
    for name, size in ((b'META-INF/encryption.xml', 200 << 20), (b'b.xhtml', 100 << 20)):
        at = data.rindex(name) - 46		# its entry in the table of contents
        data[at + 24:at + 28] = size.to_bytes(4, 'little')
    write(book, bytes(data))
    code, said = run('bin/Iindex', '-d', path('dblarge'), '-t', 'EPUB', book)
    check(code == 0 and 'larger than 256 MB together' in said and
          hits(path('dblarge'), 'pelican') == 1 and hits(path('dblarge'), 'ostrich') == 0,
          'EPUB: a limit for all files in a book together', said)

    many = write('many.sgml', ''.join('<f%d>word%d</f%d>\n' % (x, x, x)
                                      for x in range(1100)))
    for engine in ENGINES:
        db = path('fields' + engine)
        code, said = run('bin/Iindex', '-d', db, '-t', 'SGMLTAG', '-engine', engine,
                         many)
        check(code == 0 and '999' in said and hits(db, 'f500/word500') == 1 and
              hits(db, 'word1050') == 1, '%s: 1100 fields, with a message' % engine,
              said)
        code, said = show(db, 'word1050', elements='F1050')
        check('word1099' not in said, '%s: a field after number 999 is not shown '
              'as the text of others' % engine, said)

    name = write('line\nbreak', 'odd river')
    db = path('names')
    code, said = run('bin/Iindex', '-d', db, name, write('usual', 'usual river'))
    check(hits(db, 'usual') == 1 and 'Not indexed' in said,
          'Iindex: the files after one with a line break in its name', said)

    def small_files():
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (200000, 200000))
    text = write('large', ' '.join('storm%d' % x for x in range(60000)))
    small = write('small', 'a small storm')
    for engine in ENGINES:
        db = index('SIMPLE', small, engine=engine)
        done = subprocess.run([os.path.join(ROOT, 'bin/Iindex'), '-d', db,
                               '-engine', engine, text], preexec_fn=small_files,
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, timeout=60)
        check(done.returncode != 0, '%s: an index that cannot be written' % engine,
              done.stdout)


def several_databases():
    """A .vdb file."""
    folder = path('several')
    write('several/a.csv', 'name,colour\nstone one,red\n')
    write('several/b.csv', 'name,curves\nstone two,round\n')
    for name in 'ab':
        run('bin/Iindex', '-d', path('several', name.upper()), '-t', 'CSV',
            path('several', name + '.csv'))
    write('several/ALL.vdb', 'A\nB\n')
    write('several/BAD.vdb', 'A\nNONE\n')
    db = path('several', 'ALL')
    found = search(db, 'stone')
    keys = [f['key'] for f in found]
    check(len(set(keys)) == 2, 'Isearch -json: each document has its own key', keys)
    texts = [run('bin/Iget', '-d', db, '-id', k, '-p', 'F')[1] for k in keys]
    check('one' in ''.join(texts) and 'two' in ''.join(texts),
          'Iget: documents of both databases', texts)

    def api(what, **fields):
        return run('Isearch-cgi/isrch_api', WORK, REQUEST_METHOD='GET',
                   PATH_INFO='/api/v1/' + what, ISEARCH_DB_PATH=folder,
                   QUERY_STRING=urllib.parse.urlencode(fields))[1]
    said = api('search', database='ALL', q='stone')
    keys = re.findall(r'"record_key":"([^"]*)"', said)
    texts = [api('fetch', database='ALL', record_key=k) for k in keys]
    check(len(set(keys)) == 2 and 'one' in ''.join(texts) and
          'two' in ''.join(texts), 'isrch_api: documents of both databases',
          (said, texts))
    write('several/EMPTY.vdb', '')
    listed = {d.pop('name'): d for d in json.loads(
        api('databases').split('\n\n', 1)[1])['databases']}
    check(sorted(listed) == ['A', 'ALL', 'B', 'BAD', 'EMPTY'] and
          listed['BAD'] == {} and listed['EMPTY'] == {},
          'isrch_api: /databases has .vdb files, and only the name of bad ones', listed)
    listed = listed.get('ALL', {}).get('fields', [])
    check(sorted(listed) == ['COLOUR', 'CURVES', 'NAME'],
          'isrch_api: /databases has the fields of both databases, each once', listed)
    counts = {f: api('search', database='ALL', q=f + '/' + w).count('"record_key"')
              for f, w in (('NAME', 'stone'), ('COLOUR', 'red'), ('CURVES', 'round'))}
    check(counts == {'NAME': 2, 'COLOUR': 1, 'CURVES': 1},
          'isrch_api: each field in the list can be searched', counts)
    said = api('search', database='BAD', q='stone')
    check('The database NONE' in said and 'record_key' not in said,
          'isrch_api: one of the databases is missing', said)

    def form(program, *arguments, **fields):
        body = urllib.parse.urlencode(fields)
        return run('Isearch-cgi/' + program, folder, *arguments,
                   text=body.encode(), REQUEST_METHOD='POST',
                   CONTENT_LENGTH=str(len(body)))[1]
    page = form('isrch_srch', DATABASE='ALL', ISEARCH_TERM='stone',
                SEARCH_TYPE='ADVANCED', ELEMENT_SET='B')
    links = re.findall(r'ifetch\?([^"+]*)\+([^"+]*)\+([^"+]*)"', page)
    texts = {field: form('isrch_fetch', urllib.parse.unquote(name),
                         urllib.parse.unquote(key), field)
             for name, key, field in links}
    check('round' in texts.get('CURVES', '') and 'red' in texts.get('COLOUR', ''),
          'isrch_srch: links to the fields of both databases', (page, texts))
    page = form('isrch_html', DATABASE='ALL', ISEARCH_TERM='stone',
                SEARCH_TYPE='ADVANCED')
    check(' of 2' in page, 'isrch_html: both databases', page)
    page = form('search_form', 'ALL')
    check('CURVES' in page and 'COLOUR' in page, 'search_form: fields of both '
          'databases', page)


def remarks():
    """Why a query finds nothing."""
    write('remarks/a.csv', 'title,price\nthe walnut,5\nbeech,9\n')
    write('remarks/b.csv', 'title,colour\nwalnut,red\n')
    folder = path('remarks')
    write('remarks/BOTH.vdb', 'A\nB\n')

    def form(program, output):
        body = urllib.parse.urlencode({
            'DATABASE': 'A', 'SEARCH_TYPE': 'ADVANCED', 'ELEMENT_SET': 'B',
            'ISEARCH_TERM': 'titel/walnut', 'OUTPUT': output})
        return run('Isearch-cgi/' + program, folder, text=body.encode(),
                   REQUEST_METHOD='POST', CONTENT_LENGTH=str(len(body)))[1]

    def api(database, query, **fields):
        said = run('Isearch-cgi/isrch_api', folder, REQUEST_METHOD='GET',
                   PATH_INFO='/api/v1/%s/search' % database, ISEARCH_DB_PATH=folder,
                   QUERY_STRING=urllib.parse.urlencode(dict(fields, q=query)))[1]
        # The same text also goes to the log of the web server.
        answer = json.loads(said[said.index('\n{') + 1:].split('\n')[0])
        return answer['matching_record_count'], ' '.join(answer.get('warnings', []))

    for engine in ENGINES:
        for name, more in (('A', ('-o', 'numbers=PRICE')), ('B', ())):
            run('bin/Iindex', '-d', path('remarks', name), '-t', 'CSV', '-engine',
                engine, *more, path('remarks', name.lower() + '.csv'))
        for database, query, count, text in (
                ('A', 'walnut', 1, ''),
                ('A', 'oak', 0, ''),
                ('A', 'titel/walnut', 0, 'Field TITEL not present'),
                ('A', 'titel/walnut titel/beech', 0, 'Field TITEL not present'),
                ('A', 'beech titel/walnut', 1, 'Field TITEL not present'),
                ('A', 'price/cheap', 0, 'Field PRICE has numbers, and "cheap" is none'),
                ('A', 'price/>6', 1, ''),
                ('A', 'RECT{1 2 3}', 0, 'is no area'),
                ('A', 'RECT{2 1 3 4}', 0, 'no field with areas'),
                ('A', 'the', 0, 'only very common words'),
                ('A', 'the a 5', 0, 'only very common words'),
                ('A', 'the walnut', 1, ''),
                ('A', 'the oak', 0, ''),
                ('BOTH', 'colour/red', 1, ''),
                ('BOTH', 'titel/walnut', 0, 'Field TITEL not present'),
                ('BOTH', 'the', 0, 'only very common words')):
            found, said = api(database, query)
            check(found == count and (text in said if text else not said) and
                  said.count('not present') < 2,
                  'isrch_api: a remark on "%s" in %s (%s)' % (query, database, engine),
                  (found, said))
        found, said = api('A', 'the andnot walnut', search_type='boolean')
        check((found, said) == (0, ''), 'isrch_api: no remark if only one word is '
              'common (%s)' % engine, (found, said))
        for program, output, text in (
                ('isrch_srch', 'HTML', '<i>Field TITEL not present'),
                ('isrch_srch', 'JSON', '"warnings":["Field TITEL not present'),
                ('isrch_html', 'HTML', '<i>Field TITEL not present')):
            page = form(program, output)
            check(text in page, '%s: a remark in %s (%s)' % (program, output, engine),
                  page)


def missing_files():
    """A search with FTS5 finds a document whose file was deleted."""
    bodies = {'CSV': 'name,colour\nstone %d,red\n', 'JSON': '{"title": "stone %d"}\n',
              'MARKDOWN': '# stone %d\n\ntext\n', 'USPAT': 'PATN\nTTL  stone %d\n',
              'XMLNORM': '<a><title>stone %d</title></a>\n', 'SIMPLE': 'stone %d\n',
              'ONELINE': 'stone %d\n', 'FTP': 'stone %d\n', 'HTML':
              '<title>stone %d</title>\n', 'EMACSINFO': '\x1f\nFile: x,  Node: '
              'stone%d,  Up: (dir)\n\nstone\n', 'USMARC': None}
    for name, body in bodies.items():
        folder = 'missing/' + name
        files = [write('%s/%d.txt' % (folder, x), body % x if body else marc(
            ('245', '10\x1fastone %d' % x))) for x in range(3)]
        db = path(folder, 'DB')
        run('bin/Iindex', '-d', db, '-engine', 'fts5', '-t', name, *files)
        keys = {f['file']: f['key'] for f in search(db, 'stone')}
        os.remove(files[1])
        for program, brief, (found, said) in (
                ('Isearch -json', 'brief', answer('bin/Isearch', '-d', db, '-q',
                                                  '-json', 'stone')),
                ('isrch_api', 'headline', answer(
                    'Isearch-cgi/isrch_api', path(folder), REQUEST_METHOD='GET',
                    PATH_INFO='/api/v1/DB/search', ISEARCH_DB_PATH=path(folder),
                    QUERY_STRING='q=stone'))):
            files = {f.get('file', f.get('filename')): f[brief]
                     for f in (found or {}).get('results', [])}
            check(sorted(files) == ['0.txt', '1.txt', '2.txt'] and
                  files['1.txt'].strip() == '1.txt' and files['2.txt'] != '2.txt',
                  '%s: %s shows all results if one file is deleted' % (name, program),
                  (found, said))
            check('1.txt' in said and 'record' not in said,
                  '%s: %s says which file is missing, and not in the JSON' %
                  (name, program), said)
    code, said = run('bin/Iget', '-d', db, '-p', 'F', '-id',
                     keys['1.txt'] + ',' + keys['2.txt'])
    check(code == 1 and 'not there any more' in said and 'stone 2' in said,
          'Iget goes on after a document whose file is deleted', said)
    said = run('Isearch-cgi/isrch_api', path(folder), REQUEST_METHOD='GET',
               PATH_INFO='/api/v1/DB/fetch', ISEARCH_DB_PATH=path(folder),
               QUERY_STRING='record_key=' + keys['1.txt'])[1]
    check('Status: 404' in said and 'not there any more' in said,
          'isrch_api: fetch says that the file is deleted', said)
    said = run('Isearch-cgi/isrch_fetch', path(folder), 'DB', keys['1.txt'], 'F')[1]
    check('not there any more' in said, 'isrch_fetch: the file is deleted', said)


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
                 replacing, other_tools, nested_tags, phrases, index_files,
                 several_databases, remarks, missing_files, web_programs):
        try:
            test()
        except Exception as problem:		# go on with the other tests
            check(False, test.__name__, repr(problem))
finally:
    shutil.rmtree(WORK)
print('%d failed' % failed)
sys.exit(1 if failed else 0)
