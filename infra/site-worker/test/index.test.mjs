import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { handle, constantTimeEqual } from '../src/index.js';

const PASS = 'correct horse battery';
const env = {
  SITE_PASS_SHA256: createHash('sha256').update(PASS).digest('hex'),
  ASSETS: { fetch: async () => new Response('<h1>ok</h1>', { headers: { 'Content-Type': 'text/html' } }) },
};
const basic = (user, pass) => 'Basic ' + Buffer.from(`${user}:${pass}`).toString('base64');
const req = (path, auth, method = 'GET') => new Request('https://eink.cuongn.com' + path, { method, headers: auth ? { Authorization: auth } : {} });

test('no credentials -> 401 with Basic challenge', async () => {
  const r = await handle(req('/'), env);
  assert.equal(r.status, 401);
  assert.match(r.headers.get('WWW-Authenticate'), /^Basic /);
});

test('wrong password -> 401', async () => {
  assert.equal((await handle(req('/', basic('anh', 'nope')), env)).status, 401);
});

test('right password, any user -> asset with no-store on html and firmware', async () => {
  const r = await handle(req('/', basic('x', PASS)), env);
  assert.equal(r.status, 200);
  assert.equal(await r.text(), '<h1>ok</h1>');
  assert.equal(r.headers.get('Cache-Control'), 'private, no-store');
  assert.equal(r.headers.get('X-Robots-Tag'), 'noindex, nofollow');
  assert.equal((await handle(req('/firmware/firmware.bin', basic('', PASS)), env)).headers.get('Cache-Control'), 'private, no-store');
  assert.equal((await handle(req('/site.css', basic('', PASS)), env)).headers.get('Cache-Control'), 'private, max-age=300');
});

test('missing or malformed secret fails closed', async () => {
  assert.equal((await handle(req('/', basic('a', PASS)), { ...env, SITE_PASS_SHA256: '' })).status, 401);
  assert.equal((await handle(req('/', basic('a', PASS)), { ...env, SITE_PASS_SHA256: 'zz' })).status, 401);
});

test('bad base64 and missing colon -> 401', async () => {
  assert.equal((await handle(req('/', 'Basic !!!!'), env)).status, 401);
  assert.equal((await handle(req('/', 'Basic ' + Buffer.from(PASS).toString('base64')), env)).status, 401);
});

test('POST -> 405', async () => {
  assert.equal((await handle(req('/', basic('a', PASS), 'POST'), env)).status, 405);
});

test('constantTimeEqual', () => {
  assert.equal(constantTimeEqual('ab', 'ab'), true);
  assert.equal(constantTimeEqual('ab', 'ac'), false);
  assert.equal(constantTimeEqual('ab', 'abc'), false);
});

test('SITE_PUBLIC=1 serves without credentials', async () => {
  const r = await handle(req('/'), { ...env, SITE_PUBLIC: '1' });
  assert.equal(r.status, 200);
  assert.equal(r.headers.get('X-Robots-Tag'), 'noindex, nofollow');
});
