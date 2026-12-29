// SPDX-License-Identifier: Apache-2.0
export interface Client {
  issuer: string;
  clientId: string;
  redirectUri: string;
  scope: string;
}

export interface Pending {
  state: string;
  verifier: string;
}

function encode(bytes: Uint8Array) {
  return btoa(String.fromCharCode(...bytes)).replaceAll("+", "-").replaceAll("/", "_").replace(/=+$/, "");
}

const nonce = () => encode(crypto.getRandomValues(new Uint8Array(32)));
const validNonce = (value: string) => /^[A-Za-z0-9_-]{43}$/.test(value);

function validate(client: Client) {
  const issuer = new URL(client.issuer);
  const redirect = new URL(client.redirectUri);
  if (issuer.protocol !== "https:" || issuer.origin !== client.issuer ||
      redirect.protocol !== "https:" || redirect.username || redirect.password ||
      redirect.origin + redirect.pathname !== client.redirectUri ||
      !client.clientId || !client.scope.trim()) throw new TypeError("Invalid OAuth client");
}

/** Save pending in your session store and navigate to url in the browser. */
export async function begin(client: Client, signup = false) {
  validate(client);
  const state = nonce(), verifier = nonce();
  const hash = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(verifier));
  const url = new URL("/oauth/authorize", client.issuer);
  url.search = new URLSearchParams({
    response_type: "code", client_id: client.clientId, redirect_uri: client.redirectUri,
    scope: client.scope, code_challenge_method: "S256", code_challenge: encode(new Uint8Array(hash)), state,
  }).toString();
  if (signup) url.searchParams.set("screen_hint", "signup");
  return { url, pending: { state, verifier } };
}

/** Consume the saved pending value once. A declined request returns null. */
export function finish(client: Client, pending: Pending, callback: URL) {
  validate(client);
  const params = callback.searchParams;
  if (callback.href.split("?")[0] !== client.redirectUri || callback.href.includes("#") ||
      !validNonce(pending.state) || !validNonce(pending.verifier) || params.size !== 3 ||
      params.get("iss") !== client.issuer || params.get("state") !== pending.state)
    throw new TypeError("Invalid authorization response");
  if (params.get("error") === "access_denied") return null;
  const code = params.get("code");
  if (!code?.trim() || code.length > 1024) throw new TypeError("Invalid code");
  return { code, verifier: pending.verifier };
}

export function tokenBody(client: Client, grant: { code: string; verifier: string }, resource?: string) {
  validate(client);
  if (!validNonce(grant.verifier) || !grant.code?.trim()) throw new TypeError("Invalid grant");
  const fields = new URLSearchParams({
    grant_type: "authorization_code", client_id: client.clientId, redirect_uri: client.redirectUri,
    code: grant.code, code_verifier: grant.verifier,
  });
  if (resource) fields.set("resource", resource);
  return fields;
}

export type OrganizationRole = "owner" | "admin" | "member";

export interface Member {
  id: string;
  role: OrganizationRole;
}

const organizationTypes = ["publisher", "label", "band", "radio", "collective", "record_store", "festival",
  "recording_studio", "artist", "creator", "developer", "other"] as const;
export type OrganizationType = typeof organizationTypes[number];

export interface PublicOrganizationProfile {
  username: string;
  types: OrganizationType[];
  verified: boolean;
}

export interface Organization {
  id: string;
  name: string;
  role?: OrganizationRole;
  members?: Member[];
  publicProfile?: PublicOrganizationProfile;
}

export interface Profile {
  subject: string;
  alias?: string;
  organizations?: Organization[];
}

const organizationScopes = ["organizations:read", "memberships:read", "members:read"];

/** Build a /v1/me scope string including the required lower permission levels. */
export function profileScope(options: {
  alias?: boolean;
  organizations?: "list" | "role" | "members";
  publicProfile?: boolean;
} = {}) {
  const fields = ["profile"];
  if (options.alias !== undefined && typeof options.alias !== "boolean") throw new TypeError("Invalid alias access");
  if (options.alias) fields.push("alias");
  if (options.organizations !== undefined) {
    const level = ["list", "role", "members"].indexOf(options.organizations);
    if (level < 0) throw new TypeError("Invalid organization access");
    fields.push(...organizationScopes.slice(0, level + 1));
  }
  if (options.publicProfile !== undefined && typeof options.publicProfile !== "boolean")
    throw new TypeError("Invalid public profile access");
  if (options.publicProfile) {
    if (!options.organizations) throw new TypeError("Public profiles require organization access");
    fields.push("organization-profiles:read");
  }
  return fields.join(" ");
}

function profilePermissions(scope: string) {
  const fields = scope.split(" ");
  const permissions = new Set(fields);
  const depth = organizationScopes.filter(key => permissions.has(key)).length;
  const expected = ["profile", ...organizationScopes.slice(0, depth)];
  if (permissions.has("alias")) expected.push("alias");
  if (depth && permissions.has("organization-profiles:read")) expected.push("organization-profiles:read");
  if (fields.length !== expected.length || expected.some(key => !permissions.has(key)))
    throw new TypeError("Invalid profile permissions");
  return permissions;
}

function record(value: unknown): Record<string, unknown> {
  if (!value || typeof value !== "object" || Array.isArray(value)) throw new TypeError("Invalid profile");
  return value as Record<string, unknown>;
}

function field(value: unknown) {
  if (typeof value !== "string" || !value.trim()) throw new TypeError("Missing profile field");
  return value;
}

function role(value: unknown): OrganizationRole {
  if (value !== "owner" && value !== "admin" && value !== "member") throw new TypeError("Invalid role");
  return value;
}

/** Browser destinations for the signed-in person. Never append a token or subject. */
export const profileLinksURL = "https://account.dottape.dev/links";
export const organizationsURL = "https://account.dottape.dev/organizations";

/** Use only a deliberately shared public handle, never an alias or account ID. */
export function publicProfileURL(username: string): string {
  if (typeof username !== "string" || !/^[a-z][a-z0-9_]{2,23}$/.test(username))
    throw new TypeError("Invalid public username");
  return "https://dottape.dev/@" + username + "/";
}

export { publicProfileURL as organizationProfileURL };

function publicOrganizationProfile(value: unknown): PublicOrganizationProfile {
  const input = record(value);
  const username = field(input.username);
  publicProfileURL(username);
  if (Object.keys(input).length !== 3 || !["username", "types", "verified"].every(key => Object.hasOwn(input, key)) ||
      typeof input.verified !== "boolean" || !Array.isArray(input.types) || !input.types.length ||
      new Set(input.types).size !== input.types.length ||
      !input.types.every((type): type is OrganizationType => organizationTypes.includes(type)))
    throw new TypeError("Invalid public organization profile");
  return { username, types: [...input.types], verified: input.verified };
}

function entries<T>(value: unknown, read: (item: Record<string, unknown>, id: string) => T): T[] {
  if (!Array.isArray(value)) throw new TypeError("Invalid profile list");
  const ids = new Set<string>();
  return value.map(entry => {
    const item = record(entry);
    const id = field(item.id);
    if (ids.has(id)) throw new TypeError("Duplicate profile ID");
    ids.add(id);
    return read(item, id);
  });
}

/** Read the verified /v1/me response using the token's actual grant and original request. */
export function parseProfile(value: unknown, grantedScope: string, requestedScope: string): Profile {
  const allowed = profilePermissions(requestedScope);
  const granted = profilePermissions(grantedScope);
  for (const key of granted) if (!allowed.has(key)) throw new TypeError("Unexpected permission");
  const input = record(value);
  const profile: Profile = { subject: field(input.subject) };
  if (granted.has("alias") !== Object.hasOwn(input, "alias") ||
      granted.has("organizations:read") !== Object.hasOwn(input, "organizations"))
    throw new TypeError("Profile does not match granted permissions");
  if (granted.has("alias")) profile.alias = field(input.alias);
  if (granted.has("organizations:read")) {
    profile.organizations = entries(input.organizations, (item, id) => {
      const org: Organization = { id, name: field(item.name) };
      if (Object.hasOwn(item, "publicProfile")) {
        if (!granted.has("organization-profiles:read")) throw new TypeError("Unexpected public profile");
        org.publicProfile = publicOrganizationProfile(item.publicProfile);
      }
      if (granted.has("memberships:read") !== Object.hasOwn(item, "role"))
        throw new TypeError("Unexpected membership access");
      if (granted.has("memberships:read")) org.role = role(item.role);
      if (Object.hasOwn(item, "members")) {
        if (!granted.has("members:read") || (org.role !== "owner" && org.role !== "admin"))
          throw new TypeError("Unexpected roster access");
        org.members = entries(item.members, (member, id) => ({ id, role: role(member.role) }));
      }
      return org;
    });
  }
  return profile;
}
