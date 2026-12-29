// SPDX-License-Identifier: Apache-2.0
import Foundation

/// Data granted to a registered app at /v1/me. IDs are opaque and local to the app.
public struct DotTapeProfile: Sendable {
    /// Open these destinations in the system browser without a token or subject.
    public static let profileLinksURL = URL(string: "https://account.dottape.dev/links")!
    public static let organizationsURL = URL(string: "https://account.dottape.dev/organizations")!

    /// Pass only a deliberately shared public handle, never an alias or account ID.
    public static func publicProfileURL(username: String) -> URL? {
        guard username.wholeMatch(of: /[a-z][a-z0-9_]{2,23}/) != nil else { return nil }
        return URL(string: "https://dottape.dev/@\(username)/")
    }

    public enum Access: Int, Sendable { case list = 1, role, members }
    public enum Role: String, Decodable, Sendable { case owner, admin, member }
    public enum Failure: Error { case invalidPermissions, invalidProfile }
    public enum OrganizationType: String, Decodable, Sendable {
        case publisher, label, band, radio, collective, festival, artist, creator, developer, other
        case recordStore = "record_store", recordingStudio = "recording_studio"
    }

    public struct PublicOrganizationProfile: Decodable, Sendable {
        public let username: String
        public let types: [OrganizationType]
        public let verified: Bool
        public var url: URL? { DotTapeProfile.publicProfileURL(username: username) }

        // Keep unknown keys visible so a malformed identity disclosure is rejected.
        private struct Key: CodingKey {
            let stringValue: String
            var intValue: Int? { nil }
            init(stringValue: String) { self.stringValue = stringValue }
            init?(intValue: Int) { return nil }
        }

        public init(from decoder: Decoder) throws {
            let fields = try decoder.container(keyedBy: Key.self)
            guard fields.allKeys.count == 3 else { throw Failure.invalidProfile }
            username = try fields.decode(String.self, forKey: Key(stringValue: "username"))
            types = try fields.decode([OrganizationType].self, forKey: Key(stringValue: "types"))
            verified = try fields.decode(Bool.self, forKey: Key(stringValue: "verified"))
            guard DotTapeProfile.publicProfileURL(username: username) != nil,
                  !types.isEmpty, Set(types).count == types.count else { throw Failure.invalidProfile }
        }
    }

    public struct Member: Decodable, Sendable {
        public let id: String
        public let role: Role
    }

    public struct Organization: Decodable, Sendable {
        public let id: String
        public let name: String
        public let role: Role?
        public let members: [Member]?
        public let publicProfile: PublicOrganizationProfile?

        private enum CodingKeys: String, CodingKey { case id, name, role, members, publicProfile }

        public init(from decoder: Decoder) throws {
            let fields = try decoder.container(keyedBy: CodingKeys.self)
            id = try fields.decode(String.self, forKey: .id)
            name = try fields.decode(String.self, forKey: .name)
            role = fields.contains(.role) ? try fields.decode(Role.self, forKey: .role) : nil
            members = fields.contains(.members) ? try fields.decode([Member].self, forKey: .members) : nil
            publicProfile = fields.contains(.publicProfile)
                ? try fields.decode(PublicOrganizationProfile.self, forKey: .publicProfile) : nil
        }
    }

    public let subject: String
    public let alias: String?
    public let organizations: [Organization]?

    private static let permissions = ["organizations:read", "memberships:read", "members:read"]

    public static func scopes(alias: Bool = false, organizations: Access? = nil) -> [String] {
        ["profile"] + (alias ? ["alias"] : []) + permissions.prefix(organizations?.rawValue ?? 0)
    }

    public static func scopes(alias: Bool = false, organizations: Access, publicProfile: Bool) -> [String] {
        scopes(alias: alias, organizations: organizations) + (publicProfile ? ["organization-profiles:read"] : [])
    }

    private static func validate(_ scopes: [String]) throws -> Set<String> {
        let claims = Set(scopes)
        let count = permissions.filter(claims.contains).count
        var expected = Self.scopes(alias: claims.contains("alias"), organizations: Access(rawValue: count))
        if count > 0 && claims.contains("organization-profiles:read") { expected.append("organization-profiles:read") }
        guard claims == Set(expected), claims.count == scopes.count else { throw Failure.invalidPermissions }
        return claims
    }

    private struct Response: Decodable {
        let subject: String
        let alias: String?
        let organizations: [Organization]?
    }

    /// Use the token response's granted scope, which can be narrower than the login request.
    public init(data: Data, grantedScope: String, requestedScopes: [String]) throws {
        let request = try Self.validate(requestedScopes)
        let grant = try Self.validate(grantedScope.components(separatedBy: " "))
        guard grant.isSubset(of: request) else { throw Failure.invalidPermissions }
        let profile = try JSONDecoder().decode(Response.self, from: data)
        func nonempty(_ value: String) -> Bool { !value.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty }
        let items = profile.organizations ?? []
        guard nonempty(profile.subject), profile.alias.map(nonempty) ?? true,
              (profile.alias != nil) == grant.contains("alias"),
              (profile.organizations != nil) == grant.contains("organizations:read"),
              Set(items.map(\.id)).count == items.count else { throw Failure.invalidProfile }
        for item in items {
            guard nonempty(item.id), nonempty(item.name),
                  item.publicProfile == nil || grant.contains("organization-profiles:read"),
                  (item.role != nil) == grant.contains("memberships:read") else { throw Failure.invalidProfile }
            if let members = item.members {
                guard grant.contains("members:read"), item.role == .owner || item.role == .admin,
                      members.allSatisfy({ nonempty($0.id) }), Set(members.map(\.id)).count == members.count
                else { throw Failure.invalidProfile }
            }
        }
        subject = profile.subject
        alias = profile.alias
        organizations = profile.organizations
    }
}
