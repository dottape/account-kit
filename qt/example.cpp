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
    const QString appCallback = "com.example.reader://oauth/callback";
    const QString profile = "https://api.dottape.dev/v1/me";
    DotTape::Login app("reader", appCallback, "profile", profile);
    const auto request = app.authorizationUrl();
    const QUrlQuery params(request);
    if (!request.toString().startsWith("https://auth.dottape.dev/oauth/authorize?")
        || params.queryItemValue("scope") != "profile" || params.queryItemValue("state").size() != 43
        || params.queryItemValue("code_challenge_method") != "S256") return 5;
    const auto reply = appCallback.toUtf8() + "?state=" + params.queryItemValue("state").toUtf8() + "&code=sample";
    if (app.exchange(reply) || app.exchange(reply + "&iss=https://another.example")) return 6;
    const auto body = app.exchange(reply + "&iss=https%3A%2F%2Fauth.dottape.dev");
    if (!body) return 7;
    const QUrlQuery token(QString::fromLatin1(*body));
    if (token.queryItemValue("resource", QUrl::FullyDecoded) != profile
        || token.queryItemValue("redirect_uri", QUrl::FullyDecoded) != appCallback) return 8;
    return 0;
}
