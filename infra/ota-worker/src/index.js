// Private OTA channel for the lab-eink-reader vi firmware (wave 10a, not deployed).
// R2 binding OTA holds manifest.json, manifest.sig and fw/<name>.bin. Secret OTA_TOKEN_SHA256 = hex sha256 of the bearer token
// (the token itself is never stored here). Only three GET routes exist; everything else is 404, no listing.

const ROUTES = [
  { re: /^\/manifest\.json$/, key: () => 'manifest.json', type: 'application/json; charset=utf-8', fresh: true },
  { re: /^\/manifest\.sig$/, key: () => 'manifest.sig', type: 'text/plain; charset=utf-8', fresh: true },
  { re: /^\/fw\/((?!.*\.\.)[A-Za-z0-9._-]{1,80}\.bin)$/, key: (m) => 'fw/' + m[1], type: 'application/octet-stream', fresh: false },
];

const BASE_HEADERS = { 'X-Content-Type-Options': 'nosniff', 'Cache-Control': 'private, no-store' };

function reply(status, body, extra) {
  return new Response(body, { status, headers: { ...BASE_HEADERS, 'Content-Type': 'text/plain; charset=utf-8', ...extra } });
}

export function constantTimeEqual(a, b) {
  if (a.length !== b.length) return false;
  let diff = 0;
  for (let i = 0; i < a.length; i++) diff |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return diff === 0;
}

async function sha256Hex(text) {
  const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text));
  return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

export async function authorized(request, env) {
  const want = String(env.OTA_TOKEN_SHA256 || '').trim().toLowerCase();
  if (!/^[0-9a-f]{64}$/.test(want)) return false;               // secret missing or malformed: fail closed
  const m = /^Bearer ([A-Za-z0-9._~+/=-]{16,96})$/.exec(request.headers.get('Authorization') || '');
  if (!m) return false;
  return constantTimeEqual(await sha256Hex(m[1]), want);
}

export async function handle(request, env) {
  const url = new URL(request.url);
  const route = request.method === 'GET' ? ROUTES.map((r) => ({ r, m: r.re.exec(url.pathname) })).find((x) => x.m) : null;
  if (!route) return reply(404, 'not found');
  if (!(await authorized(request, env))) return reply(401, 'unauthorized', { 'WWW-Authenticate': 'Bearer' });
  let object;
  try {
    object = await env.OTA.get(route.r.key(route.m), { range: request.headers });
  } catch (e) {
    return reply(416, 'range not satisfiable');                  // R2 rejects an offset beyond the object
  }
  if (!object) return reply(404, 'not found');
  const headers = { ...BASE_HEADERS, 'Content-Type': route.r.type, 'Accept-Ranges': 'bytes' };
  if (object.httpEtag) headers.ETag = object.httpEtag;
  let status = 200;
  let length = object.size;
  if (object.range && request.headers.get('Range')) {
    const offset = object.range.offset ?? 0;
    length = object.range.length ?? object.size - offset;
    headers['Content-Range'] = `bytes ${offset}-${offset + length - 1}/${object.size}`;
    status = 206;
  }
  headers['Content-Length'] = String(length);
  return new Response(object.body, { status, headers });
}

export default { fetch: (request, env) => handle(request, env) };
