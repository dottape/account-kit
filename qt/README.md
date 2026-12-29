# DotTape Account Kit for Qt

A header-only authorization code flow helper for public native clients. Requires Qt Core 6.8 or later and C++17.

Register a client in [DotTape Developers](https://developers.dottape.dev/apps/). Include [accountkit.h](accountkit.h) in your target. Replace the client ID and callback in this example with the values for your environment.

```cpp
DotTape::Login login("example-reader", "com.example.reader://oauth/callback",
                     "profile", "https://api.dottape.dev/v1/me");
```

The client ID selects sandbox or production. The profile resource requires the callback to include `iss=https://auth.dottape.dev`. The [offline example](example.cpp) also covers a legacy loopback client.

1. Bind your registered callback endpoint first. For desktop loopback, listen only on the registered loopback IP. Verify the HTTP method, host and path. Limit request size and close the listener on completion, cancellation or timeout.
2. Keep one `DotTape::Login` in memory per attempt. Open `authorizationUrl()` in the system browser.
3. Pass the original encoded absolute callback to `exchange()`. An empty result means no token request should be sent. A matching refusal ends the attempt. Other invalid callbacks can be ignored while `pending()` remains true.
4. POST the returned bytes as `application/x-www-form-urlencoded` to `https://auth.dottape.dev/oauth/token`. Validate TLS and reject redirects. Validate the token type, expiry and granted scopes before use. Keep credentials out of logs, URLs and plain text storage.

The host owns the listener, browser, network requests and token lifecycle. This helper never needs a provider secret.

## Read a selected organization

Use the same requested scope when constructing `DotTape::Login` and parsing the successful profile response. Supply the actual token response scope as `tokenScope`. The profile body is a `QJsonObject`.

```cpp
const auto scope = DotTape::profileScope(DotTape::OrganizationAccess::Role);
const auto profile = DotTape::parseProfile(body, tokenScope, scope);
```

Use `List` for names and IDs or `Members` for the additional roster permission. A missing profile indicates invalid data. A valid profile without `organizations` allows personal mode. See [selected organizations](../README.md#selected-organizations) for partial grants.

Request `DotTape::profileScope(DotTape::OrganizationAccess::List, false, true)` only when a person chooses to disclose a public identity across apps. The final flag opts into the additional public profile scope. A request using `Disabled` with that flag returns an empty string and must be abandoned. When `organization.publicProfile` is present, `organization.publicProfile->url()` gives the link. A public profile grants no permissions.

## Open profile links

Open the selected URL in the system browser. Use only a published handle shared by the person or organization. Invalid handles return an empty `QUrl`.

```cpp
const auto editLinks = DotTape::profileLinksUrl();
const auto manageOrganizations = DotTape::organizationsUrl();
const auto sharedPage = DotTape::publicProfileUrl("side_a");
```

Run the offline example with `cmake -S . -B build`, `cmake --build build` and `ctest --test-dir build -C Debug`.
