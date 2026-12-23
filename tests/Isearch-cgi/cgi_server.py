#!/usr/bin/env python3
"""A small CGI web server for integration_tests.sh.

Usage: cgi_server.py PORT PROGRAM

Runs PROGRAM for every request under /cgi-bin/isearch_api, with the rest of
the path in PATH_INFO. Python's own "http.server --cgi" is not used because
it answers 200 whatever the program's Status line says, and because newer
Python versions no longer have it.

Like many real web servers, it does not close the program's stdin after the
request body; a program must stop reading after CONTENT_LENGTH bytes.
"""
import os
import subprocess
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PREFIX = "/cgi-bin/isearch_api"


class Handler(BaseHTTPRequestHandler):
    def run_program(self):
        path, _, query = self.path.partition("?")
        if not path.startswith(PREFIX):
            self.send_error(404)
            return
        length = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(length)
        env = dict(os.environ)
        env.update(
            GATEWAY_INTERFACE="CGI/1.1",
            SERVER_PROTOCOL="HTTP/1.1",
            REQUEST_METHOD=self.command,
            SCRIPT_NAME=PREFIX,
            PATH_INFO=path[len(PREFIX):],
            QUERY_STRING=query,
            CONTENT_TYPE=self.headers.get("Content-Type", ""),
            CONTENT_LENGTH=str(length) if length else "",
        )
        program = subprocess.Popen(
            [sys.argv[2]], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE
        )
        try:
            program.stdin.write(body)
            program.stdin.flush()
        except BrokenPipeError:
            pass  # it answered without reading the body
        output = program.stdout.read()
        try:
            program.stdin.close()
        except BrokenPipeError:
            pass
        program.wait()

        head, _, content = output.partition(b"\n\n")
        status, headers = 200, []
        for line in head.decode("latin-1").splitlines():
            name, _, value = line.partition(":")
            if name.lower() == "status":
                status = int(value.split()[0])
            else:
                headers.append((name, value.strip()))
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(content)))
        self.end_headers()
        self.wfile.write(content)

    do_GET = do_POST = run_program


ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Handler).serve_forever()
