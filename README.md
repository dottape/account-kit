# DotTape Account Kit

[Unstream](https://unstream.app/) developed and maintains Account Kit for [DotTape](https://dottape.dev/). It helps apps sign in with a .tape account using the OAuth authorization code flow with PKCE. The same flow can request registration.

Choose one implementation. Each directory includes an offline check that uses placeholder identities.

| Target | Integration | Offline check |
| --- | --- | --- |
| [Swift](swift/README.md) | Swift 6 package for iOS 17 and macOS 14 or later | Run `swift test` in `swift/` |
| [Kotlin](kotlin/README.md) | Source file for Android API 26 or later | Run the included instrumentation example on an emulator |
| [JavaScript and TypeScript](javascript/README.md) | TypeScript source for environments with Web Crypto | Run `node --test javascript/test.mjs` with Node.js 24 |
| [Qt](qt/README.md) | C++17 header for Qt Core 6.8 or later | Build the offline example and run CTest |

## Sign in with a registered app

Use the client ID and exact callback registered in [DotTape Developers](https://developers.dottape.dev/apps/). The client ID selects the environment. Both sandbox and production use the same endpoints.

| Setting | Value |
| --- | --- |
| Issuer and required callback `iss` | `https://auth.dottape.dev` |
| Authorization URL | `https://auth.dottape.dev/oauth/authorize` |
| Token URL | `https://auth.dottape.dev/oauth/token` |
| Scope | `profile` |
| Token request resource and profile URL | `https://api.dottape.dev/v1/me` |

Use an HTTPS callback for the browser. Native clients can also use a reverse-domain callback such as `com.example.reader://oauth/callback`. Replace the placeholder with a domain you control. Choose a callback without query parameters or fragments for these helpers. The examples generate 43-character states and S256 proofs. Send the resulting access token as a Bearer token only to the intended profile endpoint.

## Integrate a client

1. Register your own client ID, exact redirect URI, scopes and API resource with the issuer. The placeholder values in the examples cannot sign in to a real account. Keep trusted configuration separate from redirect parameters.
2. Start a new attempt. Open its authorization URL in the system browser or authentication session. Request signup if the person wants to create an account. Keep the pending state and verifier private to the initiating session.
3. Accept the callback only at the registered endpoint. Pass it to the same implementation with the original pending attempt. Discard pending data after success, cancellation, failure or timeout. Never retry a consumed code.
4. Send the resulting form to the issuer's HTTPS token endpoint. Reject redirects. Verify the response, token type, expiry and granted scopes before calling the intended API.

The host app owns the browser, callback registration, transport, token storage, renewal and revocation. Keep credentials and callback URLs out of logs. Native apps should use protected credential storage. No provider keys or client secrets belong in these examples. An account login does not itself grant access to media or authorize publication.

## License

[Apache License 2.0](LICENSE).
