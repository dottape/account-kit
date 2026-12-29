#pragma once

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QStringList>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <array>
#include <optional>

namespace DotTape {

// Open these settings in the system browser without a token or subject.
inline QUrl profileLinksUrl() { return QUrl("https://account.dottape.dev/links"); }
inline QUrl organizationsUrl() { return QUrl("https://account.dottape.dev/organizations"); }

// Use only a deliberately shared public handle, never an alias or account ID.
inline QUrl publicProfileUrl(const QString &username) {
    static const QRegularExpression valid(R"(\A[a-z][a-z0-9_]{2,23}\z)");
    if (!valid.match(username).hasMatch()) return {};
    return QUrl("https://dottape.dev/@" + username + "/");
}

enum class OrganizationAccess { Disabled, List, Role, Members };
enum class OrganizationRole { Owner, Admin, Member };
struct Member {
    QString id;
    OrganizationRole role;
};
struct PublicOrganizationProfile {
    QString username;
    QStringList types;
    bool verified;

    QUrl url() const { return publicProfileUrl(username); }
};
struct Organization {
    QString id, name;
    std::optional<OrganizationRole> role;
    std::optional<QList<Member>> members;
    std::optional<PublicOrganizationProfile> publicProfile;
};
struct Profile {
    QString subject;
    std::optional<QString> alias;
    std::optional<QList<Organization>> organizations;
};

inline QString profileScope(OrganizationAccess access = OrganizationAccess::Disabled, bool alias = false,
                            bool publicProfile = false) {
    if (publicProfile && access == OrganizationAccess::Disabled) return {};
    QString scope = alias ? "profile alias" : "profile";
    if (access >= OrganizationAccess::List) scope += " organizations:read";
    if (access >= OrganizationAccess::Role) scope += " memberships:read";
    if (access >= OrganizationAccess::Members) scope += " members:read";
    if (publicProfile) scope += " organization-profiles:read";
    return scope;
}

// Supply the token's actual grant and the scope requested by the initiating app.
inline std::optional<Profile> parseProfile(const QJsonObject &value, const QString &grantedScope,
                                           const QString &requestedScope) {
    auto permissions = [](const QString &scope) -> QSet<QString> {
        const auto tokens = scope.split(' ');
        const QSet<QString> fields(tokens.cbegin(), tokens.cend());
        const auto level = fields.contains("members:read") ? OrganizationAccess::Members
                         : fields.contains("memberships:read") ? OrganizationAccess::Role
                         : fields.contains("organizations:read") ? OrganizationAccess::List
                         : OrganizationAccess::Disabled;
        const auto expected = profileScope(level, fields.contains("alias"),
                                           fields.contains("organization-profiles:read")).split(' ');
        if (fields.size() != tokens.size() || fields != QSet<QString>(expected.cbegin(), expected.cend()))
            return {};
        return fields;
    };
    auto role = [](const QJsonObject &item) -> std::optional<OrganizationRole> {
        const auto name = item.value("role").toString();
        if (name == "owner") return OrganizationRole::Owner;
        if (name == "admin") return OrganizationRole::Admin;
        if (name == "member") return OrganizationRole::Member;
        return {};
    };

    const auto grant = permissions(grantedScope);
    if (grant.isEmpty() || !permissions(requestedScope).contains(grant)
        || value.contains("alias") != grant.contains("alias")
        || value.contains("organizations") != grant.contains("organizations:read")) return {};
    Profile profile;
    profile.subject = value.value("subject").toString();
    if (profile.subject.trimmed().isEmpty()) return {};
    if (value.contains("alias")) {
        profile.alias = value.value("alias").toString();
        if (profile.alias->trimmed().isEmpty()) return {};
    }
    if (!value.contains("organizations")) return profile;
    if (!value.value("organizations").isArray()) return {};
    profile.organizations.emplace();
    QSet<QString> organizationIds;
    for (const auto &entry : value.value("organizations").toArray()) {
        const auto item = entry.toObject();
        Organization org;
        org.id = item.value("id").toString();
        org.name = item.value("name").toString();
        if (org.id.trimmed().isEmpty() || org.name.trimmed().isEmpty() || organizationIds.contains(org.id)
            || item.contains("role") != grant.contains("memberships:read")) return {};
        organizationIds.insert(org.id);
        if (item.contains("publicProfile")) {
            if (!grant.contains("organization-profiles:read")) return {};
            const auto data = item.value("publicProfile").toObject();
            if (data.size() != 3 || !data.value("verified").isBool()) return {};
            PublicOrganizationProfile info{data.value("username").toString(), {}, data.value("verified").toBool()};
            const auto types = data.value("types").toArray();
            if (info.url().isEmpty() || types.isEmpty()) return {};
            static const QSet<QString> allowed{"publisher", "label", "band", "radio", "collective", "record_store",
                                               "festival", "recording_studio", "artist", "creator", "developer", "other"};
            for (const auto &type : types) {
                const auto name = type.toString();
                if (!allowed.contains(name) || info.types.contains(name)) return {};
                info.types.append(name);
            }
            org.publicProfile = info;
        }
        if (item.contains("role")) {
            org.role = role(item);
            if (!org.role) return {};
        }
        if (item.contains("members")) {
            if (!grant.contains("members:read") || org.role == OrganizationRole::Member
                || !item.value("members").isArray()) return {};
            org.members.emplace();
            QSet<QString> memberIds;
            for (const auto &child : item.value("members").toArray()) {
                const auto member = child.toObject();
                const auto id = member.value("id").toString();
                const auto memberRole = role(member);
                if (id.trimmed().isEmpty() || memberIds.contains(id) || !memberRole) return {};
                memberIds.insert(id);
                org.members->append(Member{id, *memberRole});
            }
        }
        profile.organizations->append(org);
    }
    return profile;
}

// One authorization attempt. Own the registered callback endpoint before
// launching the browser. Discard this object on cancellation or timeout.
class Login final {
public:
    using Fields = QMap<QString, QString>;
    static QString issuer() { return QStringLiteral("https://auth.dottape.dev"); }

    Login(QString clientId, QString redirectUri, QString scopes, QString audience)
        : client(clientId), redirect(redirectUri), scope(scopes), resource(audience) {}
    Login(const Login &) = delete;
    Login &operator=(const Login &) = delete;

    static QByteArray form(const Fields &fields) {
        QByteArray data;
        for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
            if (!data.isEmpty()) data += '&';
            data += QUrl::toPercentEncoding(it.key()) + "=" + QUrl::toPercentEncoding(it.value());
        }
        return data;
    }

    QUrl authorizationUrl(bool signup = false) const {
        if (state.isEmpty()) return {};
        const auto challenge = encode(QCryptographicHash::hash(verifier.toUtf8(), QCryptographicHash::Sha256));
        Fields fields{{"client_id", client}, {"redirect_uri", redirect}, {"state", state},
                      {"scope", scope}, {"response_type", "code"}, {"code_challenge", challenge},
                      {"code_challenge_method", "S256"}};
        if (signup) fields.insert("screen_hint", "signup");
        return QUrl::fromEncoded(issuer().toUtf8() + "/oauth/authorize?" + form(fields));
    }

    // Only a matching success or refusal consumes the attempt. Never log the
    // callback or returned form. POST the latter directly to the trusted issuer.
    std::optional<QByteArray> exchange(const QByteArray &callback) {
        if (state.isEmpty() || callback.size() > 8192 || !callback.startsWith(redirect.toUtf8() + '?'))
            return {};
        const auto url = QUrl::fromEncoded(callback, QUrl::StrictMode);
        if (!url.isValid() || url.hasFragment()) return {};
        Fields fields;
        for (const auto &pair : QUrlQuery(url).queryItems(QUrl::FullyDecoded)) {
            if (fields.contains(pair.first)) return {};
            fields.insert(pair.first, pair.second);
        }
        const bool requireIssuer = resource == QStringLiteral("https://api.dottape.dev/v1/me");
        if (fields.value("state") != state || (requireIssuer && !fields.contains("iss"))
            || fields.value("iss", issuer()) != issuer()) return {};
        fields.remove("iss");
        if (fields.size() != 2) return {};
        if (fields.value("error") == "access_denied") {
            state.clear();
            verifier.clear();
            return {};
        }
        const auto code = fields.value("code");
        if (code.isEmpty() || code.toUtf8().size() > 1024) return {};
        auto body = form({{"code", code}, {"code_verifier", verifier}, {"client_id", client},
                          {"redirect_uri", redirect}, {"resource", resource},
                          {"grant_type", "authorization_code"}});
        state.clear();
        verifier.clear();
        return body;
    }

    bool pending() const { return !state.isEmpty(); }

private:
    static QString encode(const QByteArray &bytes) {
        return QString::fromLatin1(bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    }
    static QString randomValue() {
        std::array<quint32, 8> bytes;
        QRandomGenerator::system()->generate(bytes.begin(), bytes.end());
        return encode(QByteArray(reinterpret_cast<const char *>(bytes.data()), sizeof(bytes)));
    }
    const QString client, redirect, scope, resource;
    QString state = randomValue(), verifier = randomValue();
};
} // namespace DotTape
