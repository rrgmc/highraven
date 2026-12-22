#include "secure/ShownName.h"
#include "secure/Tokens.h"

#include <QSet>
#include <QTest>

using namespace highraven;

class TokensTest : public QObject
{
    Q_OBJECT

private slots:
    void makesOneOfEachKind();
    void knowsTheForm_data();
    void knowsTheForm();
    void storesAHash();
    void refusesAnotherStoredForm_data();
    void refusesAnotherStoredForm();
    void comparesSecrets();
    void fitsNames_data();
    void fitsNames();
};

void TokensTest::makesOneOfEachKind()
{
    QSet<QByteArray> seen;
    for (int i = 0; i < 100; ++i) {
        for (const TokenKind kind :
             {TokenKind::Watcher, TokenKind::Ui, TokenKind::Collector, TokenKind::Viewer}) {
            const QByteArray token = newToken(kind);
            QCOMPARE(kindOfToken(token), kind);
            QVERIFY(!seen.contains(token));
            seen.insert(token);
        }
    }
    // Every random byte is in it.
    const QByteArray known =
        newToken(TokenKind::Ui, [](qsizetype count) { return QByteArray(count, '\xff'); });
    QCOMPARE(known, "hru_" + QByteArray(42, '_') + '8');
    QVERIFY(newToken(TokenKind::Collector).startsWith("hrc_"));
    QVERIFY(newToken(TokenKind::Viewer).startsWith("hrv_"));
}

void TokensTest::knowsTheForm_data()
{
    QTest::addColumn<QByteArray>("token");
    const QByteArray good = newToken(TokenKind::Watcher);
    QTest::newRow("empty") << QByteArray();
    QTest::newRow("another prefix") << "hrx_" + good.sliced(4);
    QTest::newRow("too short") << good.chopped(1);
    QTest::newRow("too long") << good + 'A';
    QTest::newRow("a line break") << good.chopped(1) + '\n';
    QTest::newRow("padding") << good.chopped(1) + '=';
    QTest::newRow("a space") << good.chopped(1) + ' ';
}

void TokensTest::knowsTheForm()
{
    QFETCH(QByteArray, token);
    QVERIFY(!kindOfToken(token));
}

void TokensTest::storesAHash()
{
    const QByteArray token = newToken(TokenKind::Watcher);
    const TokenHash hash = TokenHash::of(token);
    QVERIFY(hash.matches(token));
    QVERIFY(!hash.matches(newToken(TokenKind::Watcher)));
    QVERIFY(!hash.matches(token.chopped(1)));
    QVERIFY(!hash.matches(QByteArray()));

    const QString stored = hash.toString();
    QVERIFY(stored.startsWith(QStringLiteral("sha256:")));
    QCOMPARE(stored.size(), 7 + 64);
    QVERIFY(!stored.contains(QString::fromLatin1(token.sliced(4))));
    QCOMPARE(TokenHash::fromString(stored), hash);
    QCOMPARE(TokenHash::of("abc").toString(),
             QStringLiteral("sha256:ba7816bf8f01cfea414140de5dae2223"
                            "b00361a396177a9cb410ff61f20015ad"));

    const TokenHash none;
    QVERIFY(none.isNull());
    QCOMPARE(none.toString(), QString());
    QVERIFY(!none.matches(QByteArray()));
    QVERIFY(!none.matches(token));
}

void TokensTest::refusesAnotherStoredForm_data()
{
    QTest::addColumn<QString>("text");
    const QString good = TokenHash::of("abc").toString();
    QTest::newRow("empty") << QString();
    QTest::newRow("no prefix") << good.sliced(7);
    QTest::newRow("another function") << QStringLiteral("sha512:") + good.sliced(7);
    QTest::newRow("cut") << good.chopped(1);
    QTest::newRow("upper case") << QStringLiteral("sha256:") + good.sliced(7).toUpper();
    QTest::newRow("a token") << QString::fromLatin1(newToken(TokenKind::Ui));
}

void TokensTest::refusesAnotherStoredForm()
{
    QFETCH(QString, text);
    QVERIFY(!TokenHash::fromString(text));
}

void TokensTest::comparesSecrets()
{
    const QByteArray secret = secureRandom(32);
    QVERIFY(isSameSecret(secret, QByteArray(secret.constData(), secret.size())));
    QVERIFY(isSameSecret({}, {}));
    QVERIFY(!isSameSecret(secret, {}));
    QVERIFY(!isSameSecret(secret, secret.chopped(1)));
    for (qsizetype i = 0; i < secret.size(); ++i) {
        QByteArray other = secret;
        other[i] = static_cast<char>(other.at(i) ^ 0x01);
        QVERIFY(!isSameSecret(secret, other));
        other[i] = static_cast<char>(secret.at(i) ^ 0x80);
        QVERIFY(!isSameSecret(secret, other));
    }
}

void TokensTest::fitsNames_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("name");
    const auto row = [](const char *what, const QString &text, const QString &name) {
        QTest::newRow(what) << text << name;
    };
    row("plain", QStringLiteral("laptop"), QStringLiteral("laptop"));
    row("several words", QStringLiteral("Ana's laptop (work)"),
        QStringLiteral("Ana's laptop (work)"));
    row("other scripts", QStringLiteral("máquina ラップトップ"),
        QStringLiteral("máquina ラップトップ"));
    row("outside the basic plane", QString::fromUtf8("\xF0\x9F\x90\xA6 bird"),
        QString::fromUtf8("\xF0\x9F\x90\xA6 bird"));
    row("spaces", QStringLiteral("  a \t b\n"), QStringLiteral("a b"));
    row("a hard space", QStringLiteral("a\u00a0b"), QStringLiteral("a b"));
    row("control characters", QStringLiteral("a\u0007b\u001b[31m"), QStringLiteral("ab[31m"));
    row("turned direction", QStringLiteral("a\u202eb\u2066c"), QStringLiteral("abc"));
    row("no width", QStringLiteral("la\u200bptop"), QStringLiteral("laptop"));
    row("half a character", QStringLiteral("a") + QChar(0xd800) + QStringLiteral("b"),
        QStringLiteral("a\ufffdb"));
    row("nothing", QString(), QStringLiteral("unnamed"));
    row("nothing to show", QStringLiteral("\u200b \u0001"), QStringLiteral("unnamed"));
    row("long", QString(100, QLatin1Char('x')), QString(64, QLatin1Char('x')));
    row("long, with a wide one at the end",
        QString(63, QLatin1Char('x')) + QString::fromUtf8("\xF0\x9F\x90\xA6"),
        QString(63, QLatin1Char('x')));
}

void TokensTest::fitsNames()
{
    QFETCH(QString, text);
    QFETCH(QString, name);
    QCOMPARE(toShownName(text), name);
    QVERIFY(isShownName(name));
    QCOMPARE(isShownName(text), text == name);
    QCOMPARE(toShownName(name), name);
}

QTEST_GUILESS_MAIN(TokensTest)
#include "tst_tokens.moc"
