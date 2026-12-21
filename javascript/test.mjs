import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { begin, finish, tokenBody } from './account.ts';

const client = { issuer:'https://auth.example.org', clientId:'example', scope:'profile',
  redirectUri:'https://reader.example.org/return' };

test('browser code flow binds a fresh proof and an exact callback', async () => {
  const { url, pending } = await begin(client,true);
  assert.notEqual(pending.state, (await begin(client)).pending.state);
  assert.equal(url.searchParams.get('screen_hint'),'signup');
  assert.equal(url.searchParams.get('code_challenge'),createHash('sha256').update(pending.verifier).digest('base64url'));
  assert.ok(!url.href.includes(pending.verifier));
  const callback = new URL(client.redirectUri);
  callback.search = new URLSearchParams({state:pending.state,iss:client.issuer,code:'a+b'}).toString();
  const grant = finish(client,pending,callback);
  assert.equal(tokenBody(client,grant).get('code'),'a+b');
  for (const bad of [callback+'#fragment',callback+'&code=extra',callback.href.replace('/return','/elsewhere'),
    callback.href.replace('auth.example','invalid.example'),callback.href.replace(pending.state,'other')])
    assert.throws(() => finish(client,pending,new URL(bad)));
  callback.searchParams.delete('code');
  callback.searchParams.set('error','access_denied');
  assert.equal(finish(client,pending,callback),null);
});

test('registered profile uses the account issuer and a separate API resource', async () => {
  const app = { ...client, issuer: 'https://auth.dottape.dev' };
  const { url, pending } = await begin(app);
  assert.equal(url.origin + url.pathname, app.issuer + '/oauth/authorize');
  assert.equal(url.searchParams.get('scope'), 'profile');
  assert.equal(url.searchParams.get('code_challenge_method'), 'S256');
  assert.match(pending.state, /^[A-Za-z0-9_-]{43}$/);
  const callback = new URL(app.redirectUri);
  callback.search = new URLSearchParams({ state: pending.state, code: 'sample' });
  assert.throws(() => finish(app, pending, callback));
  callback.searchParams.set('iss', 'https://api.dottape.dev');
  assert.throws(() => finish(app, pending, callback));
  callback.searchParams.set('iss', app.issuer);
  const fields = tokenBody(app, finish(app, pending, callback), 'https://api.dottape.dev/v1/me');
  assert.equal(fields.get('resource'), 'https://api.dottape.dev/v1/me');
  assert.equal(fields.get('redirect_uri'), app.redirectUri);
});
