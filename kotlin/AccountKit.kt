// SPDX-License-Identifier: Apache-2.0
package dev.dottape.account

import android.net.Uri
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
