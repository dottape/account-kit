// SPDX-License-Identifier: Apache-2.0
package dev.dottape.account

import android.app.Activity
import android.app.Instrumentation
import android.net.Uri
import android.os.Bundle
import java.security.MessageDigest
import java.util.Base64
import java.util.concurrent.atomic.AtomicReference

/** Offline instrumentation example. No browser, accounts or network permission needed. */
class AccountCheck : Instrumentation() {
    override fun onCreate(arguments: Bundle?) {
        super.onCreate(arguments)
        start()
    }

    override fun onStart() {
        try {
            checkLogin()
            checkProfile()
            finish(Activity.RESULT_OK, Bundle().apply { putString("result", "PASS") })
        } catch (_: Exception) {
            finish(Activity.RESULT_CANCELED, Bundle().apply { putString("result", "FAIL") })
        }
    }

    private fun checkLogin() {
        val client = AccountKit("example", "org.example.reader://oauth/callback", "profile",
            "https://api.example.org", "https://auth.example.org")
        val pending = AtomicReference<AccountKit.Attempt>()
        val url = client.begin(signup = true, store = pending::set)
        val attempt = checkNotNull(pending.get())
        val proof = MessageDigest.getInstance("SHA-256").digest(attempt.verifier.toByteArray())
        check(url.getQueryParameter("code_challenge") == Base64.getUrlEncoder().withoutPadding().encodeToString(proof))
        check(url.getQueryParameter("code_challenge_method") == "S256")
        check(url.getQueryParameter("screen_hint") == "signup")
        check(url.getQueryParameter("state") == attempt.state)
        check(!url.toString().contains(attempt.verifier))
        val callback = Uri.parse(client.redirect).buildUpon()
            .appendQueryParameter("state", attempt.state)
            .appendQueryParameter("iss", client.issuer)
            .appendQueryParameter("code", "a+b&c=")
            .build()
        fun exchange(uri: Uri) = client.exchange(uri, attempt) { check(pending.compareAndSet(attempt, null)) }
        check(runCatching { exchange(callback.buildUpon().path("/elsewhere").build()) }.isFailure)
        check(runCatching { exchange(callback.buildUpon().appendQueryParameter("state", "again").build()) }.isFailure)
        check(runCatching { exchange(callback.buildUpon().fragment("extra").build()) }.isFailure)
        check(pending.get() === attempt)
        val fields = exchange(callback)
        check(fields["code"] == "a+b&c=" && fields["code_verifier"] == attempt.verifier)
        check(fields["client_id"] == client.clientId && fields["redirect_uri"] == client.redirect)
        check(fields["resource"] == client.resource && fields["grant_type"] == "authorization_code")
        check(pending.get() == null)
        check(runCatching { exchange(callback) }.isFailure)
    }

    private fun checkProfile() {
        val client = AccountKit("reader", "com.example.reader://oauth/callback", "profile",
            "https://api.dottape.dev/v1/me")
        lateinit var attempt: AccountKit.Attempt
        val url = client.begin { attempt = it }
        check(url.toString().startsWith("https://auth.dottape.dev/oauth/authorize?"))
        check(url.getQueryParameter("scope") == "profile" && attempt.state.length == 43)
        check(url.getQueryParameter("code_challenge_method") == "S256")
        val response = Uri.parse(client.redirect).buildUpon()
            .appendQueryParameter("state", attempt.state).appendQueryParameter("code", "sample")
        fun exchange(uri: Uri) = client.exchange(uri, attempt) {}
        check(runCatching { exchange(response.build()) }.isFailure)
        check(runCatching { exchange(response.build().buildUpon().appendQueryParameter("iss", "https://another.example").build()) }.isFailure)
        val fields = exchange(response.appendQueryParameter("iss", client.issuer).build())
        check(fields["resource"] == client.resource && fields["redirect_uri"] == client.redirect)
    }
}
