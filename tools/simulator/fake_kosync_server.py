#!/usr/bin/env python3
"""Simulator only (wave 6c): a tiny fake KOReader sync server on 127.0.0.1 for headless screenshots of the
"Chuyển tới / Ở lại" dialog. Speaks just the three calls the firmware makes: GET /users/auth,
GET /syncs/progress/<doc>, PUT /syncs/progress. Accepts one fake account (default demo/demo, never a real one) and
refuses everything else; keeps progress in memory only.

  python3 tools/simulator/fake_kosync_server.py --book "<file.epub>" --progress "/body/DocFragment[3]/body/p[2]/text().0" \
      --percentage 0.62 [--port 18080]

--book makes the server answer with a remote position for that book (document id = KOReader partial MD5 of the file).
Every request line is printed (no headers, no bodies). Stop with Ctrl-C / kill.
"""
import argparse, hashlib, json, sys, time
from http.server import BaseHTTPRequestHandler, HTTPServer


def partial_md5(path):
    data = open(path, 'rb').read()
    h = hashlib.md5()
    for i in range(-1, 11):
        off = 0 if i < 0 else 1024 << (2 * i)
        chunk = data[off:off + 1024]
        if not chunk:
            break
        h.update(chunk)
    return h.hexdigest()


def make_handler(args, store):
    key = hashlib.md5(args.password.encode()).hexdigest()

    class H(BaseHTTPRequestHandler):
        def log_message(self, fmt, *a):
            print('%s %s' % (self.command, self.path), flush=True)

        def reply(self, code, body=None):
            data = json.dumps(body).encode() if body is not None else b''
            self.send_response(code)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def authed(self):
            if self.headers.get('x-auth-user') == args.user and self.headers.get('x-auth-key') == key:
                return True
            self.reply(401, {'message': 'Unauthorized'})
            return False

        def do_GET(self):
            if not self.authed():
                return
            if self.path == '/users/auth':
                return self.reply(200, {'authorized': 'OK'})
            if self.path.startswith('/syncs/progress/'):
                doc = self.path.rsplit('/', 1)[1]
                if doc in store:
                    return self.reply(200, store[doc])
                return self.reply(404, {'message': 'Not found'})
            self.reply(404, {'message': 'Not found'})

        def do_PUT(self):
            if not self.authed():
                return
            n = int(self.headers.get('Content-Length') or 0)
            if self.path != '/syncs/progress' or n > 4096:
                return self.reply(404, {'message': 'Not found'})
            body = json.loads(self.rfile.read(n) or b'{}')
            doc = str(body.get('document', ''))
            store[doc] = {'document': doc, 'progress': body.get('progress', ''), 'percentage': body.get('percentage', 0),
                          'device': body.get('device', ''), 'device_id': body.get('device_id', ''), 'timestamp': int(time.time())}
            print('  stored progress=%s pct=%s' % (store[doc]['progress'], store[doc]['percentage']), flush=True)
            self.reply(200, {'document': doc, 'timestamp': store[doc]['timestamp']})
    return H


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--port', type=int, default=18080)
    ap.add_argument('--user', default='demo')
    ap.add_argument('--password', default='demo')
    ap.add_argument('--book')
    ap.add_argument('--progress', default='/body/DocFragment[1]/body')
    ap.add_argument('--percentage', type=float, default=0.5)
    ap.add_argument('--device', default='KOReader (demo phone)')
    args = ap.parse_args()
    store = {}
    if args.book:
        doc = partial_md5(args.book)
        store[doc] = {'document': doc, 'progress': args.progress, 'percentage': args.percentage, 'device': args.device,
                      'device_id': 'DEADBEEFDEADBEEFDEADBEEFDEADBEEF', 'timestamp': int(time.time())}
        print('document id %s' % doc, flush=True)
    srv = HTTPServer(('127.0.0.1', args.port), make_handler(args, store))
    print('fake KOSync on http://127.0.0.1:%d (user %s)' % (args.port, args.user), flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    sys.exit(main())
