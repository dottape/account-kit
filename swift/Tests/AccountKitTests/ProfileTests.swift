// SPDX-License-Identifier: Apache-2.0
import AccountKit
import Foundation
import Testing

private let request = DotTapeProfile.scopes(alias: true, organizations: .members)
private let full = "profile organizations:read memberships:read members:read"
private let organization = #"{"id":"one","name":"Fanzine","role":"admin","members":[{"id":"local","role":"member"}]}"#

private func profile(_ body: String, _ scope: String) throws -> DotTapeProfile {
    try DotTapeProfile(data: Data(body.utf8), grantedScope: scope, requestedScopes: request)
}

@Test func browserProfileDestinations() {
    #expect(DotTapeProfile.profileLinksURL.absoluteString == "https://account.dottape.dev/links")
    #expect(DotTapeProfile.organizationsURL.absoluteString == "https://account.dottape.dev/organizations")
    #expect(DotTapeProfile.publicProfileURL(username: "rob")?.absoluteString == "https://dottape.dev/@rob/")
    for bad in ["@rob", "UPPER", "ab", "bad/link", "rob?private=1", "rob\n"] {
        #expect(DotTapeProfile.publicProfileURL(username: bad) == nil)
    }
}

@Test func partialOrganizationConsent() throws {
    #expect(DotTapeProfile.scopes() == ["profile"])
    #expect(request == ["profile", "alias", "organizations:read", "memberships:read", "members:read"])
    #expect(try profile(#"{"subject":"a"}"#, "profile").organizations == nil)
    #expect(try profile(#"{"subject":"a","organizations":[]}"#, "profile organizations:read").organizations?.isEmpty == true)
    let body = #"{"subject":"a","organizations":[\#(organization)]}"#
    let org = try #require(try profile(body, full).organizations?.first)
    #expect(org.name == "Fanzine" && org.role == .admin)
    #expect(org.members?.first?.role == .member)
    let partial = #"{"subject":"a","organizations":[{"id":"one","name":"Fanzine","role":"member"}]}"#
    #expect(try profile(partial, full).organizations?.first?.members == nil)
}

@Test func invalidOrganizationConsent() throws {
    let body = #"{"subject":"a","organizations":[\#(organization)]}"#
    for scope in ["profile", "profile organizations:read", "profile organizations:read memberships:read",
                  "profile members:read", "profile profile", "profile write"] {
        #expect(throws: (any Error).self) { try profile(body, scope) }
    }
    #expect(throws: DotTapeProfile.Failure.invalidPermissions) {
        try DotTapeProfile(data: Data(body.utf8), grantedScope: full, requestedScopes: ["profile"])
    }
    for value in ["member", "editor", ""] {
        #expect(throws: (any Error).self) {
            try profile(body.replacingOccurrences(of: "admin", with: value), full)
        }
    }
    #expect(throws: DotTapeProfile.Failure.invalidProfile) {
        try profile(#"{"subject":"a","organizations":[\#(organization),\#(organization)]}"#, full)
    }
}

@Test func publicOrganizationProfileRequiresSeparateConsent() throws {
    let scopes = DotTapeProfile.scopes(organizations: .list, publicProfile: true)
    let grant = scopes.joined(separator: " ")
    #expect(grant == "profile organizations:read organization-profiles:read")
    #expect(DotTapeProfile.scopes(organizations: .members, publicProfile: true).joined(separator: " ") == full + " organization-profiles:read")
    func decode(_ value: String?, _ permission: String) throws -> DotTapeProfile.Organization {
        let field = value.map { #","publicProfile":\#($0)"# } ?? ""
        let body = #"{"subject":"a","organizations":[{"id":"one","name":"Fanzine"\#(field)}]}"#
        let parsed = try DotTapeProfile(data: Data(body.utf8), grantedScope: permission, requestedScopes: scopes)
        return try #require(parsed.organizations?.first)
    }
    let publication = #"{"username":"side_a","types":["artist","creator"],"verified":false}"#
    let org = try decode(publication, grant)
    #expect(org.role == nil && org.members == nil)
    #expect(org.publicProfile?.types == [.artist, .creator])
    #expect(org.publicProfile?.url?.absoluteString == "https://dottape.dev/@side_a/")
    #expect(org.publicProfile?.verified == false)
    #expect(try decode(nil, grant).publicProfile == nil)
    #expect(try decode(#"{"username":"side_b","types":["artist"],"verified":true}"#, grant).publicProfile?.verified == true)
    #expect(throws: (any Error).self) { try decode(publication, "profile organizations:read") }
    #expect(throws: (any Error).self) { try decode(publication, "profile organization-profiles:read") }
    for bad in ["null", publication.replacingOccurrences(of: "side_a", with: "../"),
                publication.replacingOccurrences(of: "artist", with: "creator"),
                publication.replacingOccurrences(of: "artist", with: "invalid"),
                publication.replacingOccurrences(of: #""artist","creator""#, with: ""),
                publication.replacingOccurrences(of: "false", with: "1"),
                publication.replacingOccurrences(of: "false", with: #"false,"role":"owner""#)] {
        #expect(throws: (any Error).self) { try decode(bad, grant) }
    }
}
