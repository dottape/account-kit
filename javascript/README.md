# DotTape Account Kit for JavaScript and TypeScript

[Unstream](https://unstream.app/) developed and maintains this package for [DotTape](https://dottape.dev/). It provides an ES2022 module and TypeScript declarations with no runtime dependencies. Your environment must support Web Crypto, URL, URLSearchParams, TextEncoder and btoa.

```sh
npm install @dottape/account-kit
```

Register an exact HTTPS callback in [DotTape Developers](https://developers.dottape.dev/apps/). Replace the example client ID and callback below. The client ID selects sandbox or production. Supply an HTTPS issuer origin without a trailing slash. This implementation requires the issuer to include a matching `iss` parameter in the callback.

```ts
import { begin, finish, tokenBody } from '@dottape/account-kit';

const client = {
  issuer: 'https://auth.dottape.dev',
  clientId: 'example-reader',
  redirectUri: 'https://reader.example.org/return',
  scope: 'profile',
};

// Create one instance per initiating session. Keep it across the browser round trip.
export function loginSession() {
  let attempt: Awaited<ReturnType<typeof begin>>['pending'] | undefined;
  return {
    async start() {
      const { url, pending } = await begin(client);
      attempt = pending;
      return url;
    },
    complete(callback: URL) {
      const saved = attempt;
      attempt = undefined;
      if (!saved) throw new Error('No pending login');
      const grant = finish(client, saved, callback);
      if (!grant) return null;
      return tokenBody(client, grant, 'https://api.dottape.dev/v1/me');
    },
    cancel() { attempt = undefined; },
  };
}
```

Open the URL from `start()` in the browser. The in-memory example suits a process that stays alive during the redirect. For a full-page navigation, use a short-lived session store with atomic retrieval and deletion. Never share a global attempt across people.

Call `complete()` with the full callback URL. A refusal returns `null`. Invalid parameters throw. On success, use the returned URLSearchParams as the form body for a POST to `/oauth/token` at the trusted issuer, with redirects disabled. The optional third argument to `tokenBody` is the resource approved for your client. See the [integration notes](https://github.com/dottape/account-kit#integrate-a-client) before exchanging a real code.

## Read a selected organization

Use the scope helper before calling `begin`. This example requests each selected organization's name and the person's role. Use `'list'` for names and IDs alone or `'members'` to request the roster as well.

```ts
import { profileScope, parseProfile } from '@dottape/account-kit';

const scope = profileScope({ organizations: 'role' });
const organizationClient = { ...client, scope };

async function readProfile(token: { access_token: string; scope: string }) {
  const response = await fetch('https://api.dottape.dev/v1/me', {
    headers: { Authorization: 'Bearer ' + token.access_token },
    redirect: 'error',
    cache: 'no-store',
  });
  if (!response.ok) throw new Error('Profile unavailable');
  return parseProfile(await response.json(), token.scope, organizationClient.scope);
}
```

Use the verified token from that request. The parser throws if the granted scopes exceed the request or the profile contains unauthorized organization fields. A narrower grant can omit `organizations`, `role` or `members`. Keep personal mode available when the user declines organization access.

For a voluntary public identity disclosure, request `profileScope({ organizations: 'list', publicProfile: true })`. The extra `organization-profiles:read` scope works with any organization access level and defaults to off. If `org.publicProfile` is present, use the exported `organizationProfileURL(org.publicProfile.username)` to build its link. A public handle is recognizable across apps. Neither it nor `verified` authorizes an action.

## Open profile links

Use the account pages for settings. Only show a public page when its owner has shared a published username.

```ts
import { profileLinksURL, organizationsURL, publicProfileURL } from '@dottape/account-kit';

// Each action runs on a separate user gesture.
const editLinks = () => location.assign(profileLinksURL);
const manageOrganizations = () => location.assign(organizationsURL);
const viewProfile = (username: string) => location.assign(publicProfileURL(username));
```

`publicProfileURL` validates the handle and throws on invalid input. The existing `organizationProfileURL` export is an alias. Keep aliases, account IDs and credentials out of these links.

## Build and test from source

In the repository's `javascript/` directory, run `npm test` with Node.js 24. The offline test constructs a synthetic callback and checks request fields, PKCE, rejection cases and cancellation. Node.js 24 can also import the original `account.ts` directly.

With the TypeScript compiler on your PATH (tested with TypeScript 6.0.3), run `npm pack` to test the source, compile JavaScript and declarations, and include the repository's Apache 2.0 license in the tarball.
