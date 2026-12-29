// SPDX-License-Identifier: Apache-2.0
package dev.dottape.account

import android.net.Uri
import org.json.JSONObject
import java.security.MessageDigest
import java.security.SecureRandom
import java.util.Base64

/** Public client for the system browser. No client secret belongs in an application. */
class AccountKit(
    val clientId: String,
    val redirect: String,
    val scope: String,
    val resource: String,
    val issuer: String = "https://auth.dottape.dev",
) {
    class Attempt(val state: String, val verifier: String)

    init {
        val origin = Uri.parse(issuer)
        require(origin.scheme == "https" && !origin.host.isNullOrEmpty() && origin.userInfo == null)
        require(issuer == "https://" + origin.encodedAuthority)
        val callback = Uri.parse(redirect)
        require(callback.isHierarchical && !callback.host.isNullOrEmpty() && callback.userInfo == null)
        require(callback.scheme == "https" || callback.scheme?.matches(Regex("[a-z][a-z0-9-]*(\\.[a-z][a-z0-9-]*){2,}")) == true)
        require(callback.query == null && callback.fragment == null && clientId.isNotBlank() && scope.isNotBlank())
        require(resource.startsWith("https://"))
    }

    private val encoder = Base64.getUrlEncoder().withoutPadding()
    private val noncePattern = Regex("[a-zA-Z0-9_-]{43}")

    fun begin(signup: Boolean = false, store: (Attempt) -> Unit): Uri {
        val random = SecureRandom()
        fun nonce() = encoder.encodeToString(ByteArray(32).also(random::nextBytes))
        val attempt = Attempt(nonce(), nonce())
        val hash = MessageDigest.getInstance("SHA-256").digest(attempt.verifier.toByteArray())
        store(attempt)
        return Uri.parse("$issuer/oauth/authorize").buildUpon()
            .appendQueryParameter("response_type", "code")
            .appendQueryParameter("client_id", clientId)
            .appendQueryParameter("redirect_uri", redirect)
            .appendQueryParameter("scope", scope)
            .appendQueryParameter("state", attempt.state)
            .appendQueryParameter("code_challenge", encoder.encodeToString(hash))
            .appendQueryParameter("code_challenge_method", "S256")
            .apply { if (signup) appendQueryParameter("screen_hint", "signup") }
            .build()
    }

    /** Delete the pending attempt atomically in consume. A failed deletion must throw. */
    fun exchange(uri: Uri, pending: Attempt, consume: () -> Unit): Map<String, String> {
        require(uri.isHierarchical && uri.fragment == null && uri.buildUpon().clearQuery().build().toString() == redirect)
        require(noncePattern.matches(pending.state) && noncePattern.matches(pending.verifier))
        require(uri.getQueryParameters("state").single() == pending.state)
        consume()
        val names = uri.queryParameterNames
        require(names == setOf("state", "code") || names == setOf("state", "code", "iss"))
        require(uri.encodedQuery?.count { it == '&' } == names.size - 1)
        if (resource == "https://api.dottape.dev/v1/me" || "iss" in names) {
            require(uri.getQueryParameters("iss").single() == issuer)
        }
        val code = uri.getQueryParameters("code").single()
        require(code.isNotBlank() && code.length <= 2048)
        return mapOf("client_id" to clientId, "resource" to resource, "redirect_uri" to redirect, "code" to code,
            "code_verifier" to pending.verifier, "grant_type" to "authorization_code")
    }
}

/** Selected /v1/me organizations. IDs are local to the requesting application. */
class DotTapeProfile private constructor(
    val subject: String,
    val alias: String?,
    val organizations: List<Organization>?,
) {
    enum class Access { LIST, ROLE, MEMBERS }
    enum class Role { OWNER, ADMIN, MEMBER }

    class Member(val id: String, val role: Role)
    class PublicOrganizationProfile internal constructor(
        val username: String,
        val types: List<String>,
        val verified: Boolean,
    ) {
        val url: String get() = publicProfileUrl(username)
    }

    class Organization @JvmOverloads constructor(
        val id: String, val name: String, val role: Role?, val members: List<Member>?,
        val publicProfile: PublicOrganizationProfile? = null,
    )

    companion object {
        // Open in the system browser without a token or subject.
        const val PROFILE_LINKS_URL = "https://account.dottape.dev/links"
        const val ORGANIZATIONS_URL = "https://account.dottape.dev/organizations"

        /** Pass only a deliberately shared public handle, never an alias or account ID. */
        fun publicProfileUrl(username: String): String {
            require(usernamePattern.matches(username))
            return "https://dottape.dev/@$username/"
        }

        private val permissions = listOf("organizations:read", "memberships:read", "members:read")
        private val usernamePattern = Regex("[a-z][a-z0-9_]{2,23}")
        private val organizationTypes = setOf("publisher", "label", "band", "radio", "collective", "record_store",
            "festival", "recording_studio", "artist", "creator", "developer", "other")

        fun scope(alias: Boolean = false, organizations: Access? = null): String = buildList {
            add("profile")
            if (alias) add("alias")
            if (organizations != null) addAll(permissions.take(organizations.ordinal + 1))
        }.joinToString(" ")

        fun scope(alias: Boolean = false, organizations: Access, publicProfile: Boolean): String =
            scope(alias, organizations) + if (publicProfile) " organization-profiles:read" else ""

        private fun validate(fields: String): Set<String> {
            val tokens = fields.split(' ')
            val claims = tokens.toSet()
            val depth = permissions.count { it in claims }
            val access = Access.entries.getOrNull(depth - 1)
            val expected = if (access == null) scope("alias" in claims)
                else scope("alias" in claims, access, "organization-profiles:read" in claims)
            require(claims.size == tokens.size && claims == expected.split(' ').toSet())
            return claims
        }

        private fun JSONObject.text(key: String) = requireNotNull((get(key) as? String)?.takeIf { it.isNotBlank() })
        private fun JSONObject.role() = Role.entries.first { it.name.lowercase() == text("role") }

        private fun JSONObject.publicProfile(): PublicOrganizationProfile {
            require(length() == 3)
            val username = text("username")
            require(usernamePattern.matches(username))
            val values = getJSONArray("types")
            val types = List(values.length()) { requireNotNull(values.get(it) as? String) }
            require(types.isNotEmpty() && types.distinct().size == types.size && organizationTypes.containsAll(types))
            return PublicOrganizationProfile(username, types, requireNotNull(get("verified") as? Boolean))
        }

        private fun <T> JSONObject.items(key: String, read: (JSONObject, String) -> T): List<T> {
            val items = getJSONArray(key)
            val ids = mutableSetOf<String>()
            return List(items.length()) { index ->
                val item = items.getJSONObject(index)
                val id = item.text("id")
                require(ids.add(id))
                read(item, id)
            }
        }

        /** Use the scope returned by the token endpoint, even if the request included more. */
        fun parse(value: JSONObject, grantedScope: String, requestedScope: String): DotTapeProfile {
            val grant = validate(grantedScope)
            require(validate(requestedScope).containsAll(grant))
            require(value.has("alias") == ("alias" in grant))
            require(value.has("organizations") == ("organizations:read" in grant))
            val alias = if (value.has("alias")) value.text("alias") else null
            val organizations = if (!value.has("organizations")) null else value.items("organizations") { org, id ->
                require(org.has("role") == ("memberships:read" in grant))
                val role = if (org.has("role")) org.role() else null
                val members = if (!org.has("members")) null else {
                    require("members:read" in grant && (role == Role.OWNER || role == Role.ADMIN))
                    org.items("members") { member, memberId -> Member(memberId, member.role()) }
                }
                val info = if (!org.has("publicProfile")) null else {
                    require("organization-profiles:read" in grant)
                    org.getJSONObject("publicProfile").publicProfile()
                }
                Organization(id, org.text("name"), role, members, info)
            }
            return DotTapeProfile(value.text("subject"), alias, organizations)
        }
    }
}
