# AccountKit for Swift

A public OAuth client for .tape accounts on iOS 17 and macOS 14 or later. Swift 6, no package dependencies. Register your own client, exact callback, audience and scopes with the issuer. Add this directory as a local Swift package in Xcode and link the AccountKit product.

## Example

```swift
import AccountKit
import Foundation

func begin() throws -> DotTapeLogin {
    try DotTapeLogin(issuer: URL(string: "https://auth.dottape.dev")!,
                     clientID: "example-reader", redirect: "com.example.reader://oauth/callback",
                     resource: "https://api.dottape.dev/v1/me", scopes: ["profile"])
}

func finish(_ attempt: DotTapeLogin, callback: URL) throws -> URLRequest {
    try attempt.tokenRequest(for: callback)
}
```

Replace the example identifiers with [your registered values](https://developers.dottape.dev/apps/). The client ID selects the environment. Keep a single fresh attempt in memory and open `attempt.authorizationURL` in a system authentication session. For this profile resource the callback must match the configured redirect and state and include the exact issuer in `iss`.

Send the resulting request exactly once in an ephemeral HTTPS session with redirects disabled. Discard the attempt after completion, cancellation or failure. The app must check the token response, expiry and granted scopes, store credentials in the system keychain and handle revocation. Never log the callback, verifier or token request. No client secret belongs in a native app.

Run `swift test` to exercise PKCE request construction and callback validation offline.
