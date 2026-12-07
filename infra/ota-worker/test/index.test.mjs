import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { handle, constantTimeEqual } from '../src/index.js';

const TOKEN = 'test-token-0123456789abcdef';
const SHA = createHash('sha256').update(TOKEN).digest('hex');
const BIN = new Uint8Array(1000).map((_, i) => i % 251);

function fakeR2() {
  const files = { 'manifest.json': new TextEncoder().encode('{"v":1}\n'), 'manifest.sig': new TextEncoder().encode('ab\n'), 'fw/a-1.bin': BIN };
  return {
    async get(key, opts) {
      const data = files[key];
      if (!data) return null;
      const range = /^bytes=(\d+)-$/.exec(opts?.range?.get?.('Range') || '');
      if (range) {
        const offset = Number(range[1]);
        if (offset >= data.length) throw new Error('bad range');
        return { size: data.length, httpEtag: '"e"', range: { offset, length: data.length - offset }, body: data.slice(offset) };
      }
      return { size: data.length, httpEtag: '"e"', body: data };
    },
    async list() { throw new Error('listing must never be called'); },
  };
}
const env = () => ({ OTA: fakeR2(), OTA_TOKEN_SHA256: SHA });
const req = (path, headers = {}, method = 'GET') => new Request('https://ota.example' + path, { method, headers });
const auth = { Authorization: 'Bearer ' + TOKEN };

test('401 without or with a wrong bearer token', async () => {
  assert.equal((await handle(req('/manifest.json'), env())).status, 401);
  assert.equal((await handle(req('/manifest.json', { Authorization: 'Bearer wrong-token-0123456789abcdef' }), env())).status, 401);
  assert.equal((await handle(req('/manifest.json', { Authorization: 'Basic ' + TOKEN }), env())).status, 401);
  assert.equal((await handle(req('/fw/a-1.bin'), env())).status, 401);
});

test('fail closed when the secret is missing or malformed', async () => {
  assert.equal((await handle(req('/manifest.json', auth), { OTA: fakeR2() })).status, 401);
  assert.equal((await handle(req('/manifest.json', auth), { OTA: fakeR2(), OTA_TOKEN_SHA256: 'zz' })).status, 401);
});

test('the three routes serve with a valid token', async () => {
  const m = await handle(req('/manifest.json', auth), env());
  assert.equal(m.status, 200);
  assert.equal(await m.text(), '{"v":1}\n');
  assert.equal((await handle(req('/manifest.sig', auth), env())).status, 200);
  const f = await handle(req('/fw/a-1.bin', auth), env());
  assert.equal(f.status, 200);
  assert.equal(f.headers.get('Content-Length'), '1000');
  assert.equal(f.headers.get('Content-Type'), 'application/octet-stream');
  assert.equal(f.headers.get('Cache-Control'), 'private, no-store');
});

test('Range resume returns 206 with an exact Content-Range', async () => {
  const r = await handle(req('/fw/a-1.bin', { ...auth, Range: 'bytes=400-' }), env());
  assert.equal(r.status, 206);
  assert.equal(r.headers.get('Content-Range'), 'bytes 400-999/1000');
  assert.equal(r.headers.get('Content-Length'), '600');
  assert.equal((await r.arrayBuffer()).byteLength, 600);
  assert.equal((await handle(req('/fw/a-1.bin', { ...auth, Range: 'bytes=5000-' }), env())).status, 416);
});

test('everything else is 404 (also without a token), no listing, no traversal, GET only', async () => {
  for (const p of ['/', '/fw/', '/fw', '/fw/a-1.bin/', '/fw/..%2Fmanifest.json', '/fw/a%2F..%2Fb.bin', '/fw/..bin', '/fw/x.txt', '/other', '/manifest.json/x', '/fw/a-1.BIN'])
    assert.equal((await handle(req(p, auth), env())).status, 404, p);
  assert.equal((await handle(req('/manifest.json', auth, 'POST'), env())).status, 404);
  assert.equal((await handle(req('/fw/missing.bin', auth), env())).status, 404);
});

test('constantTimeEqual', () => {
  assert.ok(constantTimeEqual('abc', 'abc'));
  assert.ok(!constantTimeEqual('abc', 'abd'));
  assert.ok(!constantTimeEqual('abc', 'ab'));
});
