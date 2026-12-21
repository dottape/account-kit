import CryptoKit
import Foundation
import Security

/// One public-client authorization attempt. Keep the instance in memory until its browser returns.
public struct DotTapeLogin: Sendable {
    public enum Failure: Error { case configuration, randomness, callback, cancelled }

    public let issuer: URL
    public let clientID: String
    public let redirect: String
    public let resource: String
    public let scopes: [String]
    public let signup: Bool
    let verifier, state: String

    public init(issuer: URL, clientID: String, redirect: String, resource: String,
                scopes: [String], signup: Bool = false) throws {
        guard issuer.scheme == "https", issuer.host != nil, issuer.user == nil, issuer.password == nil,
              issuer.query == nil, issuer.fragment == nil, !clientID.isEmpty,
              let callback = URLComponents(string: redirect), let scheme = callback.scheme,
              !["http", "file", "data", "javascript"].contains(scheme.lowercased()),
              callback.host != nil, callback.user == nil, callback.password == nil,
              callback.query == nil, callback.fragment == nil,
              let audience = URL(string: resource), audience.scheme == "https", audience.host != nil,
              !scopes.isEmpty, scopes.allSatisfy({ !$0.isEmpty && !$0.contains(where: \.isWhitespace) })
        else { throw Failure.configuration }
        self.issuer = issuer
        self.clientID = clientID
        self.redirect = redirect
        self.resource = resource
        self.scopes = scopes
        self.signup = signup
        verifier = try Self.random()
        state = try Self.random()
    }

    private static func random() throws -> String {
        var bytes = [UInt8](repeating: 0, count: 32)
        guard SecRandomCopyBytes(kSecRandomDefault, bytes.count, &bytes) == errSecSuccess else {
            throw Failure.randomness
        }
        return encode(Data(bytes))
    }

    private static func encode(_ data: Data) -> String {
        data.base64EncodedString().replacingOccurrences(of: "+", with: "-")
            .replacingOccurrences(of: "/", with: "_").replacingOccurrences(of: "=", with: "")
    }

    public var authorizationURL: URL {
        var fields = ["client_id": clientID, "redirect_uri": redirect, "response_type": "code", "state": state,
                      "scope": scopes.joined(separator: " "),
                      "code_challenge": Self.encode(Data(SHA256.hash(data: Data(verifier.utf8)))),
                      "code_challenge_method": "S256"]
        if signup { fields["screen_hint"] = "signup" }
        return issuer.appending(path: "oauth/authorize").appending(queryItems: fields.map(URLQueryItem.init))
    }

    /// Validate the complete redirect, state and issuer before releasing exchange fields.
    public func exchange(_ url: URL) throws -> [String: String] {
        guard url.absoluteString.hasPrefix(redirect + "?"),
              let parts = URLComponents(url: url, resolvingAgainstBaseURL: false), parts.fragment == nil,
              let items = parts.queryItems,
              resource != "https://api.dottape.dev/v1/me" || items.contains(where: { $0.name == "iss" }),
              items.count == (items.contains(where: { $0.name == "iss" }) ? 3 : 2),
              items.allSatisfy({ $0.name != "iss" || $0.value == issuer.absoluteString }),
              items.first(where: { $0.name == "state" })?.value == state else { throw Failure.callback }
        if items.contains(where: { $0.name == "error" && $0.value == "access_denied" }) { throw Failure.cancelled }
        guard let code = items.first(where: { $0.name == "code" })?.value, !code.isEmpty, code.utf8.count <= 1024
        else { throw Failure.callback }
        return ["grant_type": "authorization_code", "client_id": clientID, "redirect_uri": redirect,
                "code": code, "code_verifier": verifier, "resource": resource]
    }

    public func tokenRequest(for callback: URL) throws -> URLRequest {
        var request = URLRequest(url: issuer.appending(path: "oauth/token"), cachePolicy: .reloadIgnoringLocalCacheData)
        request.httpMethod = "POST"
        request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        request.httpBody = try Self.form(exchange(callback))
        return request
    }

    public static func form(_ fields: [String: String]) throws -> Data {
        let allowed = CharacterSet(charactersIn: "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~")
        let pairs = try fields.map { key, value in
            guard let name = key.addingPercentEncoding(withAllowedCharacters: allowed),
                  let encoded = value.addingPercentEncoding(withAllowedCharacters: allowed) else {
                throw Failure.configuration
            }
            return name + "=" + encoded
        }
        return Data(pairs.joined(separator: "&").utf8)
    }
}
