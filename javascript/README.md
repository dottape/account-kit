# DotTape Account Kit for JavaScript and TypeScript

Use [account.ts](account.ts) in an environment with Web Crypto, URL, URLSearchParams, TextEncoder and btoa. Node.js 24 runs the TypeScript directly. For browser JavaScript, transpile the module to ES2022 with your existing TypeScript toolchain and import the emitted JavaScript.

Register an exact HTTPS callback for your own client. Supply an HTTPS issuer origin without a trailing slash. This implementation requires the issuer to include a matching `iss` parameter in the callback.

```ts
import { begin, finish, tokenBody } from './account.ts';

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
    async start(signup = false) {
      const { url, pending } = await begin(client, signup);
      attempt = pending;
      return url;
    },
    complete(callback: URL) {
      const saved = attempt;
      attempt = undefined;
      if (!saved) throw new Error('No pending login');
      const grant = finish(client, saved, callback);
      if (!grant) return null;
      return tokenBody(client, grant, 'https://api.example.org');
    },
    cancel() { attempt = undefined; },
  };
}
```

Open the URL from `start()` in the browser. The in-memory example suits a process that stays alive during the redirect. For a full-page navigation, use a short-lived session store with atomic retrieval and deletion. Never share a global attempt across people.

Call `complete()` with the full callback URL. A refusal returns `null`. Invalid parameters throw. On success, use the returned URLSearchParams as the form body for a POST to `/oauth/token` at the trusted issuer, with redirects disabled. The optional third argument to `tokenBody` is the resource approved for your client. See the [integration notes](../README.md) before exchanging a real code.

## Test

Run `node --test test.mjs` from this directory. The test constructs a synthetic callback and checks request fields, PKCE, rejection cases and cancellation offline.
