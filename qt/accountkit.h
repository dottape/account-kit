#pragma once

#include <QCryptographicHash>
#include <QMap>
#include <QRandomGenerator>
#include <QUrl>
#include <QUrlQuery>
#include <array>
#include <optional>

namespace DotTape {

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
