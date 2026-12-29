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

    const auto scopes = DotTape::profileScope(DotTape::OrganizationAccess::Members);
    if (DotTape::profileScope() != "profile"
        || scopes != "profile organizations:read memberships:read members:read") return 9;
    QJsonObject account{{"subject", "reader"}};
    const auto partial = DotTape::parseProfile(account, "profile", scopes);
    if (!partial || partial->organizations) return 10;
    account.insert("organizations", QJsonArray{});
    const auto empty = DotTape::parseProfile(account, "profile organizations:read", scopes);
    if (!empty || !empty->organizations || !empty->organizations->isEmpty()) return 11;
    const QJsonObject member{{"id", "local"}, {"role", "member"}};
    QJsonObject org{{"id", "one"}, {"name", "Fanzine"}, {"role", "admin"}, {"members", QJsonArray{member}}};
    account.insert("organizations", QJsonArray{org});
    const auto parsed = DotTape::parseProfile(account, scopes, scopes);
    if (!parsed || !parsed->organizations || parsed->organizations->size() != 1) return 12;
    const auto &roster = parsed->organizations->first().members;
    if (!roster || roster->size() != 1 || roster->first().role != DotTape::OrganizationRole::Member) return 13;
    if (DotTape::parseProfile(account, scopes, "profile")
        || DotTape::parseProfile(account, "profile organizations:read memberships:read", scopes)
        || DotTape::parseProfile(account, "profile members:read", scopes)) return 14;
    account.insert("organizations", QJsonArray{org, org});
    if (DotTape::parseProfile(account, scopes, scopes)) return 15;
    org.insert("role", "member");
    account.insert("organizations", QJsonArray{org});
    if (DotTape::parseProfile(account, scopes, scopes)) return 16;
    const auto listed = DotTape::profileScope(DotTape::OrganizationAccess::List, false, true);
    if (listed != "profile organizations:read organization-profiles:read"
        || !DotTape::profileScope(DotTape::OrganizationAccess::Disabled, false, true).isEmpty()
        || DotTape::profileScope(DotTape::OrganizationAccess::Members, false, true) != scopes + " organization-profiles:read")
        return 17;
    QJsonObject publication{{"username", "side_a"}, {"types", QJsonArray{"artist", "creator"}}, {"verified", false}};
    QJsonObject issue{{"id", "one"}, {"name", "Fanzine"}};
    account.insert("organizations", QJsonArray{issue});
    if (!DotTape::parseProfile(account, listed, listed)) return 18;
    issue.insert("publicProfile", publication);
    account.insert("organizations", QJsonArray{issue});
    const auto disclosed = DotTape::parseProfile(account, listed, listed);
    if (!disclosed || !disclosed->organizations || disclosed->organizations->size() != 1) return 19;
    const auto &info = disclosed->organizations->first().publicProfile;
    if (!info || info->url().toString() != "https://dottape.dev/@side_a/" || info->verified
        || disclosed->organizations->first().role || DotTape::parseProfile(account, "profile organizations:read", listed)
        || DotTape::parseProfile(account, "profile organization-profiles:read", listed)) return 20;
    auto invalid = [&](const QString &field, const QJsonValue &value) {
        auto bad = publication;
        bad.insert(field, value);
        issue.insert("publicProfile", bad);
        account.insert("organizations", QJsonArray{issue});
        return !DotTape::parseProfile(account, listed, listed);
    };
    if (!invalid("username", "bad/link") || !invalid("username", "side_a\n") || !invalid("types", QJsonArray{})
        || !invalid("types", QJsonArray{"band", "band"}) || !invalid("types", QJsonArray{"unsupported"})
        || !invalid("verified", 1) || !invalid("role", "owner") || invalid("types", QJsonArray{"artist"})) return 21;
    if (DotTape::profileLinksUrl().toString() != "https://account.dottape.dev/links"
        || DotTape::organizationsUrl().toString() != "https://account.dottape.dev/organizations"
        || DotTape::publicProfileUrl("rob").toString() != "https://dottape.dev/@rob/") return 22;
    for (const auto &bad : {"@rob", "UPPER", "ab", "bad/link", "rob?private=1", "rob\n"})
        if (!DotTape::publicProfileUrl(bad).isEmpty()) return 23;
    return 0;
}
