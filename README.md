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

## Websites, social pages and streaming profiles

Open [profile links](https://account.dottape.dev/links) in the system browser to manage your website, social pages and streaming profiles or choose links for an organization you own. Examples include Facebook Pages, Instagram, X, Spotify and Apple Music. Each person chooses what to make public. Use [organizations](https://account.dottape.dev/organizations) to manage membership and organization profiles. Send no token, subject, email address or redirect parameters to either destination.

The public page for an explicitly shared handle is `https://dottape.dev/@username/`. A valid handle alone does not establish that a page is published. Never guess one from a display name or stable ID. A public page links to external services without giving the app access to their accounts. These browser destinations need no additional OAuth scopes and do not add fields to `/v1/me`.

## Selected organizations

The optional profile helpers request read access for registered apps. They default to `profile`. Use the lowest access level your feature needs and add `alias` only to display the signed-in person's chosen name.

| Access | Additional scope at this level | Profile fields |
| --- | --- | --- |
| List | `organizations:read` | `organizations` contains only the selected organizations, each with `id` and `name` |
| Role | `memberships:read` | Each selected organization also includes the signed-in person's `role` |
| Members | `members:read` | Owners and admins can also receive `members`, with an opaque `id` and `role` for each member |

Each level includes the preceding scopes. Use the actual token response scope and the original request when parsing the response to `GET https://api.dottape.dev/v1/me`. A person may grant fewer scopes. An omitted `organizations` field means access was withheld. An empty list means no organization is currently available to the app. A missing roster gives no information about the number of members.

Treat IDs as opaque and specific to the app and environment. A member ID also belongs to one organization. Never join accounts across apps by name or alias. Roles are `owner`, `admin` and `member`. Apps define their own content permissions. Check current membership on the server before authorizing a protected action. Manage invitations and roles in the .tape account.

### Public organization profiles

Request `organization-profiles:read` separately to show a public handle or link to a public page. This opt-in scope requires `organizations:read` and works independently of role and roster access. The helpers append it last. Each selected organization can still omit `publicProfile` when the organization has no public profile or the person withholds the additional consent.

A public username voluntarily discloses an identity that can be recognized across apps. Neither the username nor the verification badge grants permissions. Use the opaque ID for app-local records. Build links only from a validated username, e.g. `https://dottape.dev/@side_a/`.

The optional `publicProfile` object accepts exactly these fields.

| Field | Accepted values |
| --- | --- |
| `username` | 3–24 lowercase ASCII letters, digits or underscores, starting with a letter |
| `types` | One or more distinct values from `publisher`, `label`, `band`, `radio`, `collective`, `record_store`, `festival`, `recording_studio`, `artist`, `creator`, `developer`, `other` |
| `verified` | A Boolean indicating whether the public profile carries a verification badge |

## License

[Apache License 2.0](LICENSE).
