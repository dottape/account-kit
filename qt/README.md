# DotTape Account Kit for Qt

A header-only authorization code flow helper for public native clients. Requires Qt Core 6.8 or later and C++17.

Register your client, redirect URI, requested scopes and resource with DotTape. The values in [the offline example](example.cpp) are placeholders. Include [accountkit.h](accountkit.h) in your target.

1. Bind your registered callback endpoint first. For desktop loopback, listen only on the registered loopback IP. Verify the HTTP method, host and path. Limit request size and close the listener on completion, cancellation or timeout.
2. Keep one `DotTape::Login` in memory per attempt. Open `authorizationUrl()` in the system browser. Pass `true` for the signup hint.
3. Pass the original encoded absolute callback to `exchange()`. An empty result means no token request should be sent. A matching refusal ends the attempt. Other invalid callbacks can be ignored while `pending()` remains true.
4. POST the returned bytes as `application/x-www-form-urlencoded` to `https://auth.dottape.dev/oauth/token`. Validate TLS and reject redirects. Validate the token type, expiry and granted scopes before use. Keep credentials out of logs, URLs and plain text storage.

The host owns the listener, browser, network requests and token lifecycle. This helper never needs a provider secret.

Run the offline example with `cmake -S . -B build`, `cmake --build build` and `ctest --test-dir build -C Debug`.
