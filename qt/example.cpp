#include "accountkit.h"

int main() {
    const QString callback = "http://127.0.0.1:49152/oauth/callback";
    DotTape::Login login("example-client", callback, "profile", "https://api.example.org");
    const auto url = login.authorizationUrl();
    const QUrlQuery query(url);
    const auto state = query.queryItemValue("state").toUtf8();
    if (state.size() != 43 || query.queryItemValue("code_challenge_method") != "S256") return 1;
    // Simulate the registered receiver. No network request or real code is used.
    const auto target = callback.toUtf8() + "?state=" + state + "&code=example";
    if (login.exchange(target + "&state=other") || login.exchange(target + "&iss=https://example.org")) return 2;
    const auto result = login.exchange(target);
    if (!result || login.pending() || login.exchange(target)) return 3;
    const QUrlQuery fields(QString::fromLatin1(*result));
    const auto verifier = fields.queryItemValue("code_verifier").toUtf8();
    const auto challenge = QCryptographicHash::hash(verifier, QCryptographicHash::Sha256)
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    if (verifier.size() != 43 || query.queryItemValue("code_challenge").toUtf8() != challenge) return 4;
    return 0;
}
