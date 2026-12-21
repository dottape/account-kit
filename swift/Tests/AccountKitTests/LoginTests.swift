import Foundation
import Testing
@testable import AccountKit

private func login(signup: Bool = false) throws -> DotTapeLogin {
    try DotTapeLogin(issuer: URL(string: "https://auth.example.org")!, clientID: "example",
                     redirect: "org.example.viewer://oauth/callback", resource: "https://api.example.org",
                     scopes: ["profile"], signup: signup)
}

@Test func validatesStateAndIssuerBeforeBuildingTokenRequest() throws {
    let first = try login()
    let second = try login(signup: true)
    #expect(first.state != second.state)
    #expect(!first.authorizationURL.absoluteString.contains(first.verifier))
    #expect(first.authorizationURL.absoluteString.contains("code_challenge_method=S256"))
    #expect(second.authorizationURL.absoluteString.contains("screen_hint=signup"))
    let callback = first.redirect + "?state=" + first.state + "&code=a%2Bb%26c%3D"
    let request = try first.tokenRequest(for: URL(string: callback + "&iss=https%3A%2F%2Fauth.example.org")!)
    #expect(request.url?.absoluteString == "https://auth.example.org/oauth/token")
    #expect(request.httpMethod == "POST")
    let body = String(decoding: try #require(request.httpBody), as: UTF8.self)
    #expect(body.contains("code=a%2Bb%26c%3D"))
    #expect(body.contains("code_verifier=" + first.verifier))
    #expect(throws: DotTapeLogin.Failure.callback) { try second.exchange(URL(string: callback)!) }
    for bad in [callback + "#fragment", callback + "&code=x", callback + "&iss=https://another.example",
                callback.replacingOccurrences(of: "oauth/", with: "wrong/")] {
        #expect(throws: DotTapeLogin.Failure.callback) { try first.exchange(URL(string: bad)!) }
    }
    let denied = first.redirect + "?state=" + first.state + "&error=access_denied"
    #expect(throws: DotTapeLogin.Failure.cancelled) { try first.exchange(URL(string: denied)!) }
}

@Test func registeredProfileRequiresTheExactIssuer() throws {
    let issuer = "https://auth.dottape.dev"
    let login = try DotTapeLogin(issuer: URL(string: issuer)!, clientID: "reader",
                                 redirect: "com.example.reader://oauth/callback",
                                 resource: "https://api.dottape.dev/v1/me", scopes: ["profile"])
    #expect(login.authorizationURL.absoluteString.hasPrefix(issuer + "/oauth/authorize?"))
    #expect(login.state.count == 43)
    #expect(login.authorizationURL.absoluteString.contains("scope=profile"))
    #expect(login.authorizationURL.absoluteString.contains("code_challenge_method=S256"))
    let callback = login.redirect + "?state=" + login.state + "&code=sample"
    for suffix in ["", "&iss=https://another.example", "&iss=" + issuer + "/"] {
        #expect(throws: DotTapeLogin.Failure.callback) { try login.exchange(URL(string: callback + suffix)!) }
    }
    let fields = try login.exchange(URL(string: callback + "&iss=https%3A%2F%2Fauth.dottape.dev")!)
    #expect(fields["resource"] == login.resource)
    #expect(fields["redirect_uri"] == login.redirect)
}
