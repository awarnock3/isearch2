#!/usr/bin/env python3
"""
Tests of isearch_mcp.py, against the real programs. Needs bin/Iindex and
Isearch-cgi/isrch_api. Usage: python3 mcp-search-server/test_isearch_mcp.py
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SERVER = os.path.join(HERE, 'isearch_mcp.py')
META = 'io.modelcontextprotocol/'
STATELESS = {META + 'protocolVersion': '2026-07-28', META + 'clientCapabilities': {}}


class Client:
    def __init__(self, **environment):
        clean = {k: v for k, v in os.environ.items() if not k.startswith('ISEARCH_')}
        self.process = subprocess.Popen(
            [sys.executable, SERVER], env={**clean, **environment},
            stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.count = 0

    def send(self, line):
        self.process.stdin.write(line.encode() + b'\n')
        self.process.stdin.flush()

    def receive(self):
        return json.loads(self.process.stdout.readline())

    def request(self, method, params=None, meta=None):
        self.count += 1
        params = dict(params or {})
        if meta:
            params['_meta'] = meta
        self.send(json.dumps({'jsonrpc': '2.0', 'id': self.count,
                              'method': method, 'params': params}))
        answer = self.receive()
        assert answer['id'] == self.count, answer
        return answer

    def tool(self, name, **arguments):
        return self.request('tools/call', {'name': name, 'arguments': arguments},
                            STATELESS)['result']

    def close(self):
        self.process.stdin.close()
        code = self.process.wait(10)
        self.process.stdout.close()
        return code


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.TemporaryDirectory()
        texts = os.path.join(cls.folder.name, 'texts')
        os.mkdir(texts)
        for number in range(1, 13):
            with open(os.path.join(texts, f'{number:02}.html'), 'w') as f:
                f.write(f'<html><head><title>Letter {number:02}</title></head><body>'
                        + 'whale ' * number + ('tapes' if number == 3 else '')
                        + '</body></html>')
        with open(os.path.join(texts, 'old.html'), 'wb') as f:
            f.write(b'<html><head><title>Latin</title></head>'
                    b'<body>caf\xe9 walrus</body></html>')
        with open(os.path.join(texts, 'french.html'), 'wb') as f:
            f.write('<html><head><title>French</title></head>'
                    '<body>Un chef-d\u2019\u0153uvre \u00e9crit</body></html>'.encode())
        cls.path = os.path.join(cls.folder.name, 'db')
        os.mkdir(cls.path)
        subprocess.run([os.path.join(ROOT, 'bin', 'Iindex'), '-d',
                        os.path.join(cls.path, 'LETTERS'), '-t', 'HTML',
                        '-r', texts], check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)

    @classmethod
    def tearDownClass(cls):
        cls.folder.cleanup()

    def setUp(self):
        self.client = Client(ISEARCH_DB_PATH=self.path)

    def tearDown(self):
        self.assertEqual(self.client.close(), 0)

    def ok(self, result):
        self.assertFalse(result['isError'], result)
        self.assertEqual(json.loads(result['content'][0]['text']),
                         result['structuredContent'])
        return result['structuredContent']

    def test_handshake(self):
        for asked, given in (('2025-06-18', '2025-06-18'), ('2099-01-01', '2025-11-25')):
            result = self.client.request('initialize', {
                'protocolVersion': asked, 'capabilities': {},
                'clientInfo': {'name': 'test', 'version': '1'}})['result']
            self.assertEqual(result['protocolVersion'], given)
        self.client.send('{"jsonrpc":"2.0","method":"notifications/initialized"}')
        self.assertEqual(self.client.request('ping')['result'], {})
        tools = self.client.request('tools/list')['result']['tools']
        self.assertEqual([tool['name'] for tool in tools],
                         ['list_databases', 'search_records', 'fetch_record'])

    def test_stateless(self):
        result = self.client.request('server/discover', meta=STATELESS)['result']
        self.assertIn('2026-07-28', result['supportedVersions'])
        self.assertEqual(result['resultType'], 'complete')
        result = self.client.request('tools/list', meta=STATELESS)['result']
        self.assertEqual(result['cacheScope'], 'public')

    def test_protocol_errors(self):
        def code(answer):
            return answer['error']['code']
        self.assertEqual(code(self.client.request('tools/list')), -32602)
        old = {**STATELESS, META + 'protocolVersion': '1900-01-01'}
        answer = self.client.request('tools/list', meta=old)
        self.assertEqual(code(answer), -32022)
        self.assertIn('2026-07-28', answer['error']['data']['supported'])
        self.assertEqual(code(self.client.request('no/such', meta=STATELESS)), -32601)
        self.assertEqual(code(self.client.request(
            'tools/call', {'name': 'delete_all'}, STATELESS)), -32602)
        self.client.send('{not json')
        self.assertEqual(code(self.client.receive()), -32700)
        self.client.send('42')
        self.assertEqual(code(self.client.receive()), -32600)

    def test_databases(self):
        entry, = self.ok(self.client.tool('list_databases'))['databases']
        self.assertEqual(entry['name'], 'LETTERS')
        self.assertEqual(entry['total_records'], 14)
        self.assertIn('TITLE', entry['fields'])
        self.assertEqual(entry['operators'], ['or', 'and', 'andnot'])
        self.assertIs(entry['stemming'], False)

    def test_search(self):
        def search(query, **more):
            return self.ok(self.client.tool('search_records', database='LETTERS',
                                            query=query, **more))
        page = search('whale', max_hits=5)
        self.assertEqual(page['matching_record_count'], 12)
        self.assertEqual(page['results'][0]['headline'], 'Letter 12')
        self.assertEqual(page['results'][0]['score'], 100)
        keys = []
        while True:
            keys += [result['record_key'] for result in page['results']]
            if 'next_start' not in page:
                break
            page = search('whale', max_hits=5, start=page['next_start'])
        self.assertEqual(len(set(keys)), 12)
        self.assertEqual(search('whale tapes', match='all')['matching_record_count'], 1)
        self.assertEqual(search('the whale tapes', match='all')['matching_record_count'], 1)
        self.assertEqual(search('whale andnot tapes', match='boolean')
                         ['matching_record_count'], 11)
        self.assertEqual(search('title/"letter 03"')['matching_record_count'], 1)
        self.assertEqual(search('nothinglikethis')['matching_record_count'], 0)
        self.assertNotIn('note', search('nothinglikethis'))
        self.assertIn('No field author', search('author/whale')['note'])
        self.assertIn('AUTHOR not present', search('whale author/whale')['note'])
        self.assertIn('very common words', search('the')['note'])
        # json.dumps() writes these as \u0153 and \u00e9.
        self.assertEqual(search('\u00e9crit')['results'][0]['headline'], 'French')
        self.assertEqual(search('chef-d\u2019\u0153uvre \u00e9crit', match='all')['matching_record_count'], 1)
        self.assertNotIn('note', search('"read/write whale"'))

    def test_fetch(self):
        page = self.ok(self.client.tool('search_records', database='LETTERS', query='walrus'))
        key = page['results'][0]['record_key']
        whole = self.ok(self.client.tool('fetch_record', database='LETTERS', record_key=key))
        self.assertIn('walrus', whole['content'])
        self.assertNotIn('next_character', whole)
        text, start = '', 0
        while start is not None:
            part = self.ok(self.client.tool('fetch_record', database='LETTERS', record_key=key,
                                            start_character=start, max_characters=30))
            text += part['content']
            start = part.get('next_character')
        self.assertEqual(text, whole['content'])
        title = self.ok(self.client.tool('fetch_record', database='LETTERS', record_key=key,
                                         element_set='TITLE'))
        self.assertEqual(title['content'].strip(), 'Latin')

    def test_changed_book(self):
        book = os.path.join(self.folder.name, 'book.epub')
        shutil.copy(os.path.join(ROOT, 'data', 'EPUB', 'lighthouse.epub'), book)
        path = os.path.join(self.folder.name, 'books')
        os.mkdir(path)
        subprocess.run([os.path.join(ROOT, 'bin', 'Iindex'), '-d',
                        os.path.join(path, 'BOOKS'), '-t', 'EPUB', book],
                       check=True, stdout=subprocess.DEVNULL)
        client = Client(ISEARCH_DB_PATH=path)
        for gone in (False, True):
            if gone:
                os.remove(book)
            page = self.ok(client.tool('search_records', database='BOOKS', query='mackerel'))
            hit = page['results'][0]
            self.assertEqual('warning' in hit, gone)
            record = self.ok(client.tool('fetch_record', database='BOOKS',
                                         record_key=hit['record_key']))
            self.assertEqual('warning' in record, gone)
        self.assertEqual(client.close(), 0)

    def test_tool_errors(self):
        for part, name, arguments in (
                ('"query" is missing', 'search_records', {'database': 'LETTERS'}),
                ('Unknown argument "q"', 'search_records',
                 {'database': 'LETTERS', 'query': 'x', 'q': 'x'}),
                ('at most 100', 'search_records',
                 {'database': 'LETTERS', 'query': 'x', 'max_hits': 1000}),
                ('type integer', 'search_records',
                 {'database': 'LETTERS', 'query': 'x', 'start': True}),
                ('one of: any', 'search_records',
                 {'database': 'LETTERS', 'query': 'x', 'match': 'near'}),
                ('This database has no NEAR', 'search_records',
                 {'database': 'LETTERS', 'query': 'whale near tapes', 'match': 'boolean'}),
                ('404', 'search_records', {'database': 'NOPE', 'query': 'x'}),
                ('404', 'search_records', {'database': '../db/LETTERS', 'query': 'whale'}),
                ('Record not found', 'fetch_record',
                 {'database': 'LETTERS', 'record_key': 'nokey'}),
                ('Unknown database', 'fetch_record',
                 {'database': '../x', 'record_key': '1'})):
            with self.subTest(part):
                result = self.client.tool(name, **arguments)
                self.assertTrue(result['isError'], result)
                self.assertIn(part, result['content'][0]['text'])

    def test_allow_list(self):
        client = Client(ISEARCH_DB_PATH=self.path, ISEARCH_API_ALLOWLIST='OTHER')
        self.assertEqual(self.ok(client.tool('list_databases'))['databases'], [])
        self.assertTrue(client.tool('search_records', database='LETTERS',
                                    query='whale')['isError'])
        client.close()

    def test_web_api(self):
        seen = []

        class Handler(BaseHTTPRequestHandler):
            def do_POST(self):
                seen.append((self.path, self.headers.get('Authorization'), json.loads(
                    self.rfile.read(int(self.headers['Content-Length'])))))
                found = self.path == '/base/search'
                body = json.dumps({'matching_record_count': 0, 'results': []}
                                  if found else {'detail': 'Go away'}).encode()
                self.send_response(200 if found else 403)
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *arguments):
                pass

        web = HTTPServer(('127.0.0.1', 0), Handler)
        threading.Thread(target=web.serve_forever, daemon=True).start()
        client = Client(ISEARCH_API_URL=f'http://127.0.0.1:{web.server_port}/base/',
                        ISEARCH_API_AUTHORIZATION='Bearer secret')
        self.ok(client.tool('search_records', database='D', query='caf\u00e9'))
        self.assertEqual(seen[0][1], 'Bearer secret')
        self.assertEqual(seen[0][2]['q'], 'caf\u00e9')
        result = client.tool('fetch_record', database='a b', record_key='1')
        self.assertIn('Go away', result['content'][0]['text'])
        self.assertEqual(seen[1][0], '/base/a%20b/fetch')
        web.shutdown()
        web.server_close()
        self.assertTrue(client.tool('list_databases')['isError'])
        client.close()


if __name__ == '__main__':
    unittest.main()
