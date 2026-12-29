import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { begin, finish, tokenBody, profileScope, parseProfile, organizationProfileURL,
  profileLinksURL, organizationsURL, publicProfileURL } from './account.ts';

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

const list = 'profile organizations:read';
const role = list + ' memberships:read';
const roster = role + ' members:read';
const issue = { id: 'opaque', name: 'Fanzine' };
const editor = { ...issue, role: 'owner' };
const member = { id: 'app-local', role: 'member' };
const user = { subject: 'reader' };
const account = { ...user, organizations: [{ ...editor, members: [member] }] };
const publicScope = list + ' organization-profiles:read';
const publication = { username: 'side_a', types: ['publisher', 'collective'], verified: false };
const disclosed = { ...user, organizations: [{ ...issue, publicProfile: publication }] };

test('hosted account settings and explicitly shared public handles use separate destinations', () => {
  assert.equal(profileLinksURL, 'https://account.dottape.dev/links');
  assert.equal(organizationsURL, 'https://account.dottape.dev/organizations');
  assert.equal(publicProfileURL('rob'), 'https://dottape.dev/@rob/');
  assert.equal(publicProfileURL('side_a'), organizationProfileURL('side_a'));
  assert.throws(() => publicProfileURL('rob?private=1'));
});

test('public organization profiles are opt-in independently of roles and rosters', async () => {
  assert.equal(profileScope({ organizations: 'list', publicProfile: true }), publicScope);
  assert.equal(profileScope({ organizations: 'list', publicProfile: false }), list);
  assert.equal(profileScope({ organizations: 'members', publicProfile: true }), roster + ' organization-profiles:read');
  assert.throws(() => profileScope({ publicProfile: true }));
  assert.throws(() => profileScope({ organizations: 'list', publicProfile: 'true' }));
  const { url } = await begin({ ...client, scope: publicScope });
  assert.equal(url.searchParams.get('scope'), publicScope);
  assert.deepEqual(parseProfile(disclosed, publicScope, publicScope), disclosed);
  const privateProfile = { ...user, organizations: [issue] };
  assert.deepEqual(parseProfile(privateProfile, publicScope, publicScope), privateProfile);
  assert.deepEqual(parseProfile(privateProfile, list, publicScope), privateProfile);
  assert.equal(organizationProfileURL(publication.username), 'https://dottape.dev/@side_a/');
  assert.throws(() => parseProfile(disclosed, publicScope, list));
  assert.throws(() => parseProfile(disclosed, list, publicScope));
  assert.throws(() => parseProfile(user, 'profile organization-profiles:read', publicScope));
});

test('public metadata never confers membership or allows malformed public links', () => {
  const check = publicProfile => parseProfile({ ...user, organizations: [{ ...issue, publicProfile }] }, publicScope, publicScope);
  for (const username of ['a', 'ABC', '2abc', 'a/b', 'a.b', 'a'.repeat(25), 'side_a\n']) {
    assert.throws(() => organizationProfileURL(username));
    assert.throws(() => check({ ...publication, username }));
  }
  for (const types of [[], ['radio', 'radio'], ['unknown'], ['publisher', 0], {}, null])
    assert.throws(() => check({ ...publication, types }));
  for (const value of [null, {}, { ...publication, verified: 1 }, { ...publication, role: 'owner' }])
    assert.throws(() => check(value));
  const item = check({ ...publication, verified: true }).organizations[0];
  for (const types of [['artist'], ['creator'], ['artist', 'creator']])
    assert.deepEqual(check({ ...publication, types }).organizations[0].publicProfile.types, types);
  assert.equal(item.publicProfile.verified, true);
  assert.equal(item.role, undefined);
  assert.equal(item.members, undefined);
});

test('organization permissions are opt-in and include dependencies', async () => {
  assert.equal(profileScope(), 'profile');
  assert.equal(profileScope({ alias: true }), 'profile alias');
  assert.equal(profileScope({ organizations: 'list' }), list);
  assert.equal(profileScope({ organizations: 'role' }), role);
  assert.equal(profileScope({ organizations: 'members' }), roster);
  const scope = profileScope({ alias: true, organizations: 'members' });
  assert.equal(scope, 'profile alias organizations:read memberships:read members:read');
  assert.equal((await begin({ ...client, scope })).url.searchParams.get('scope'), scope);
  assert.throws(() => profileScope({ organizations: 'unknown' }));
  assert.throws(() => profileScope({ alias: 'false' }));
});

test('parses only the selected organization data, with optional grants withheld', () => {
  const request = profileScope({ alias: true, organizations: 'members' });
  assert.deepEqual(parseProfile(user, 'profile', request), user);
  assert.deepEqual(parseProfile({ ...user, alias: 'A' }, 'alias profile', request), { ...user, alias: 'A' });
  for (const [granted, organizations] of [[list, []], [list, [issue]], [role, [editor]],
    [roster, [{ ...issue, role: 'member' }]], [roster, account.organizations]]) {
    const value = { ...user, organizations };
    assert.deepEqual(parseProfile(value, granted, request), value);
  }
  assert.deepEqual(parseProfile({ ...account, email: 'private' }, roster, request), account);
});

test('rejects invalid grants, extra information and malformed memberships', () => {
  for (const scopes of ['alias', 'profile profile', 'profile memberships:read', list + ' members:read', 'profile write'])
    assert.throws(() => parseProfile(user, scopes, roster));
  assert.throws(() => parseProfile(account, roster, 'profile'));
  assert.throws(() => parseProfile({ ...user, alias: 'A' }, 'profile', 'profile alias'));
  assert.throws(() => parseProfile(account, 'profile', roster));
  assert.throws(() => parseProfile(account, list, roster));
  assert.throws(() => parseProfile(account, role, roster));
  for (const organizations of [undefined, null, {}, [null], [editor, editor], [issue],
    [{ ...editor, role: 'publisher' }], [{ ...editor, id: '' }], [{ ...editor, name: false }],
    [{ ...editor, role: 'member', members: [] }], [{ ...editor, members: [member, member] }],
    [{ ...editor, members: [{ id: 'invalid', role: 'publisher' }] }]])
    assert.throws(() => parseProfile({ ...user, organizations }, roster, roster));
});
