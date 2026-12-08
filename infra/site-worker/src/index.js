// Private site for the lab-eink-reader vi firmware (wave 15): intro page + Web Serial installer.
// Not for distribution (Personal-Study licence): every path needs the password.
// Secret SITE_PASS_SHA256 = hex sha256 of the password; the password itself is never stored here.
// The browser caches Basic credentials per origin, so the installer's same-origin fetches of firmware/*.bin pass too.

const BASE_HEADERS = {
  'X-Content-Type-Options': 'nosniff',
  'Referrer-Policy': 'no-referrer',
  'X-Frame-Options': 'DENY',
  'X-Robots-Tag': 'noindex, nofollow',
};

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
  const want = String(env.SITE_PASS_SHA256 || '').trim().toLowerCase();
  if (!/^[0-9a-f]{64}$/.test(want)) return false; // secret missing or malformed: fail closed
  const m = /^Basic ([A-Za-z0-9+/=]{4,200})$/.exec(request.headers.get('Authorization') || '');
  if (!m) return false;
  let decoded;
  try {
    decoded = new TextDecoder().decode(Uint8Array.from(atob(m[1]), (c) => c.charCodeAt(0)));
  } catch {
    return false;
  }
  const colon = decoded.indexOf(':');
  if (colon < 0) return false;
  return constantTimeEqual(await sha256Hex(decoded.slice(colon + 1)), want); // any user name
}

function withHeaders(response, extra) {
  const headers = new Headers(response.headers);
  for (const [k, v] of Object.entries({ ...BASE_HEADERS, ...extra })) headers.set(k, v);
  return new Response(response.body, { status: response.status, statusText: response.statusText, headers });
}

export async function handle(request, env) {
  if (!['GET', 'HEAD'].includes(request.method)) return withHeaders(new Response('method not allowed', { status: 405 }), { Allow: 'GET, HEAD' });
  if (env.SITE_PUBLIC !== "1" && !(await authorized(request, env))) { // SITE_PUBLIC=1: owner chose an open site (09/12/2026)
    return withHeaders(new Response('Cần mật khẩu.', { status: 401 }), {
      'WWW-Authenticate': 'Basic realm="lab-eink", charset="UTF-8"',
      'Content-Type': 'text/plain; charset=utf-8',
      'Cache-Control': 'no-store',
    });
  }
  const path = new URL(request.url).pathname;
  const fresh = path === '/' || path.endsWith('.html') || path.endsWith('.json') || path.startsWith('/firmware/');
  return withHeaders(await env.ASSETS.fetch(request), { 'Cache-Control': fresh ? 'private, no-store' : 'private, max-age=300' });
}

export default { fetch: handle };
