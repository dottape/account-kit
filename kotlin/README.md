# DotTape Account Kit for Android

Copy [AccountKit.kt](AccountKit.kt) to `src/main/java/dev/dottape/account/` in an Android module. The helper uses Android Uri and the platform Base64 encoder. Use Android API 26 or later.

Register an HTTPS App Link or a private reverse-domain scheme with an authority and path. Configure Android to deliver that URI to your app. Use your own registered values in place of these examples.

```kotlin
import android.net.Uri
import dev.dottape.account.AccountKit
import java.util.concurrent.atomic.AtomicReference

class Login {
    private val client = AccountKit(
        clientId = "example-reader",
        redirect = "com.example.reader://oauth/callback",
        scope = "profile",
        resource = "https://api.dottape.dev/v1/me",
    )
    private val pending = AtomicReference<AccountKit.Attempt>()

    fun begin(): Uri = client.begin(store = pending::set)

    fun finish(callback: Uri): Map<String, String> {
        val attempt = checkNotNull(pending.get())
        return client.exchange(callback, attempt) {
            check(pending.compareAndSet(attempt, null))
        }
    }

    fun cancel() { pending.set(null) }
}
```

Keep one `Login` instance in memory across the browser round trip. Open the URI returned by `begin()` in the system browser. Pass the original callback URI to `finish()`. A matching state invokes the consume closure before the remaining fields are checked. Abort if validation or atomic deletion throws. Clear the attempt on cancellation or timeout. After process death, restart sign-in.

The default issuer is `https://auth.dottape.dev`. A profile callback for `https://api.dottape.dev/v1/me` must include that exact `iss`. Use the [registered client ID](https://developers.dottape.dev/apps/) for the desired environment. Form-encode the returned map exactly once and POST it to `/oauth/token` on that issuer. See the [integration notes](../README.md) for the host's responsibilities.

## Read a selected organization

Set the client scope with `DotTapeProfile.scope(organizations = DotTapeProfile.Access.ROLE)`. Use `LIST` for names and IDs or `MEMBERS` for the additional roster permission. Pass the successful profile response and the token response scope to the parser.

```kotlin
val profile = DotTapeProfile.parse(org.json.JSONObject(body), tokenScope, client.scope)
```

Handle a missing `profile.organizations` as personal mode. See [selected organizations](../README.md#selected-organizations) for partial grants.

Request `DotTapeProfile.scope(organizations = DotTapeProfile.Access.LIST, publicProfile = true)` only when a person chooses to disclose a public identity across apps. Use `organization.publicProfile?.url` for the link. A public profile is optional and grants no permissions.

## Open profile links

Open the selected URL in the system browser. Use only a published handle shared by the person or organization. Invalid handles throw `IllegalArgumentException`.

```kotlin
val editLinks = DotTapeProfile.PROFILE_LINKS_URL
val manageOrganizations = DotTapeProfile.ORGANIZATIONS_URL
val sharedPage = DotTapeProfile.publicProfileUrl("side_a")
```

## Offline instrumentation check

Use a dedicated Android library module with namespace `dev.dottape.account`, the default test application ID and the source file above. Copy [AccountCheck.kt](AccountCheck.kt) into `src/androidTest/java/dev/dottape/account/`. Configure the runner in the module's `build.gradle.kts`.

```kotlin
android {
    namespace = "dev.dottape.account"
    defaultConfig {
        minSdk = 26
        testInstrumentationRunner = "dev.dottape.account.AccountCheck"
    }
}
```

Build with `gradle assembleDebugAndroidTest` from the standalone module. With a dedicated emulator selected through `ANDROID_SERIAL`, run the following.

```sh
adb install -r build/outputs/apk/androidTest/debug/*-debug-androidTest.apk
adb shell am instrument -w -r dev.dottape.account.test/dev.dottape.account.AccountCheck
```

Expect `result=PASS` and `INSTRUMENTATION_CODE: -1`. The check uses synthetic callbacks and requires no network permission. It covers the PKCE challenge, exact redirect, state, duplicate parameters, fragments and one-time consumption.
