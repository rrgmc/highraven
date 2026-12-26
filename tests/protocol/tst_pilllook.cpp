#include "protocol/PillLook.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

// The beginning of a PNG, which is all that is looked at.
QByteArray image(int side = PillLook::kImageSide, const QByteArray &rest = "rest")
{
    const char last = char(side);
    return QByteArray::fromHex("89504e470d0a1a0a0000000d49484452000000") + last +
           QByteArray::fromHex("000000") + last + rest;
}

} // namespace

class PillLookTest : public QObject
{
    Q_OBJECT

private slots:
    void saysWhatItShows();
    void isPlainUntilChosen();
    void goesThroughJson();
    void readsWhatItDoesNotKnow();
    void takesNoMoreThanItsLimits();
    void refusesAMistake_data();
    void refusesAMistake();
    void takesAnImage();
};

void PillLookTest::saysWhatItShows()
{
    using Shows = PillLook::Shows;
    QCOMPARE(PillLook().labelFor(u"laptop"_s), u"laptop"_s);
    QCOMPARE((PillLook{{}, Shows::Text, u"Lap"_s}.labelFor(u"laptop"_s)), u"Lap"_s);
    QCOMPARE((PillLook{{}, Shows::Text, {}}.labelFor(u"laptop"_s)), u"laptop"_s);
    QCOMPARE((PillLook{{}, Shows::Icon, u"Lap"_s}.labelFor(u"laptop"_s)), QString());
}

void PillLookTest::isPlainUntilChosen()
{
    PillLooks looks;
    QVERIFY(looks.of(u"machine"_s, u"laptop"_s).isPlain());
    const PillLook look{u"lucide:laptop"_s, PillLook::Shows::Icon, {}};
    looks.set(u"machine"_s, u"laptop"_s, look);
    QCOMPARE(looks.of(u"machine"_s, u"laptop"_s), look);
    QVERIFY(looks.of(u"account"_s, u"laptop"_s).isPlain()); // of another field
    looks.set(u"machine"_s, u"laptop"_s, {});
    QVERIFY(looks.isEmpty());
}

void PillLookTest::goesThroughJson()
{
    PillLooks looks;
    looks.set(u"machine"_s, u"laptop"_s, {u"lucide:laptop"_s, PillLook::Shows::Text, u"Lap"_s});
    looks.set(u"agent"_s, u"claude"_s, {u"brand:claude"_s, PillLook::Shows::Icon, {}});
    QCOMPARE(PillLooks::fromJson(looks.toJson()), looks);
}

void PillLookTest::readsWhatItDoesNotKnow()
{
    const QJsonArray json{
        QJsonObject{{"field"_L1, "machine"_L1},
                    {"value"_L1, "laptop"_L1},
                    {"icon"_L1, "newer:laptop"_L1},
                    {"shows"_L1, "hologram"_L1}},
        QJsonObject{{"field"_L1, "machine"_L1}, {"shows"_L1, "icon"_L1}}, // of nothing
        QJsonObject{{"field"_L1, "account"_L1},
                    {"value"_L1, "work"_L1},
                    {"shows"_L1, "text"_L1},
                    {"text"_L1, QString(100, u'x')}}};
    const PillLooks looks = PillLooks::fromJson(json);
    QCOMPARE(looks.of(u"machine"_s, u"laptop"_s),
             (PillLook{u"newer:laptop"_s, PillLook::Shows::Name, {}}));
    QCOMPARE(looks.of(u"account"_s, u"work"_s).text.size(), PillLook::kMostText);
    QCOMPARE(looks.toJson().size(), 2);
}

void PillLookTest::takesNoMoreThanItsLimits()
{
    QJsonArray json{QJsonObject{{"field"_L1, "machine"_L1},
                                {"value"_L1, QString(ChosenLook::kMostValue + 1, u'x')},
                                {"shows"_L1, "icon"_L1}},
                    QJsonObject{{"field"_L1, "machine"_L1},
                                {"value"_L1, "laptop"_L1},
                                {"icon"_L1, QString(PillLook::kMostIcon + 1, u'x')},
                                {"shows"_L1, "icon"_L1}}};
    QVERIFY(PillLooks::fromJson(json).isEmpty());
    for (int i = 0; i < PillLooks::kMost + 5; ++i)
        json.append(
            ChosenLook{u"machine"_s, QString::number(i), {{}, PillLook::Shows::Icon, {}}}.toJson());
    QCOMPARE(PillLooks::fromJson(json).size(), PillLooks::kMost);
}

void PillLookTest::refusesAMistake_data()
{
    QTest::addColumn<QJsonObject>("changes");
    QTest::addColumn<QString>("named");
    QTest::newRow("no pill's field") << QJsonObject{{"field"_L1, "category"_L1}} << u"field"_s;
    QTest::newRow("no value") << QJsonObject{{"value"_L1, " "_L1}} << u"value"_s;
    QTest::newRow("a long value") << QJsonObject{{"value"_L1,
                                                  QString(ChosenLook::kMostValue + 1, u'x')}}
                                  << u"value"_s;
    QTest::newRow("an icon that is no text") << QJsonObject{{"icon"_L1, 5}} << u"icon"_s;
    QTest::newRow("a long icon") << QJsonObject{{"icon"_L1, QString(PillLook::kMostIcon + 1, u'x')}}
                                 << u"icon"_s;
    QTest::newRow("shows") << QJsonObject{{"shows"_L1, "hologram"_L1}} << u"shows"_s;
    QTest::newRow("a long text") << QJsonObject{{"text"_L1, QString(PillLook::kMostText + 1, u'x')}}
                                 << u"text"_s;
}

void PillLookTest::refusesAMistake()
{
    QFETCH(const QJsonObject, changes);
    QFETCH(const QString, named);
    const ChosenLook right{
        u"machine"_s, u"laptop"_s, {u"lucide:laptop"_s, PillLook::Shows::Text, u"Lap"_s}};
    QJsonObject json = right.toJson();
    QString error;
    const auto read = ChosenLook::fromJson(json, error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->field, right.field);
    QCOMPARE(read->value, right.value);
    QCOMPARE(read->look, right.look);
    for (auto it = changes.begin(); it != changes.end(); ++it)
        json.insert(it.key(), it.value());
    QVERIFY(!ChosenLook::fromJson(json, error));
    QVERIFY2(error.contains(u'"' + named + u'"'), qPrintable(error));
}

void PillLookTest::takesAnImage()
{
    QVERIFY(PillLook::isImage(image()));
    QVERIFY(!PillLook::isImage(image(64)));
    QVERIFY(!PillLook::isImage(image().first(20)));
    QVERIFY(!PillLook::isImage("GIF89a" + image()));
    QVERIFY(!PillLook::isImage(
        image(PillLook::kImageSide, QByteArray(PillLook::kMostImage, 'x'))));

    const QString id = PillLook::imageId(image());
    QVERIFY(PillLook::isImageId(id));
    QVERIFY(id.size() <= PillLook::kMostIcon);
    const ChosenLook shop{
        u"project"_s, u"example/shop"_s, {id, PillLook::Shows::Name, {}, image()}};
    QString error;
    const auto read = ChosenLook::fromJson(shop.toJson(), error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->look, shop.look);

    PillLooks looks;
    looks.set(shop.field, shop.value, shop.look);
    QCOMPARE(PillLooks::fromJson(looks.toJson()), looks);
    QCOMPARE(looks.imageOf(id), image());
    QCOMPARE(looks.imageOf(u"image:0"_s), QByteArray());
    QCOMPARE(looks.imageBytes(), image().size());

    // One that is not what its ID says is refused, and read as no image.
    QJsonObject json = shop.toJson();
    json.insert("image"_L1,
                QString::fromLatin1(image(PillLook::kImageSide, "other").toBase64()));
    QVERIFY(!ChosenLook::fromJson(json, error));
    QVERIFY(error.contains("\"icon\""_L1));
    QCOMPARE(PillLooks::fromJson({json}).of(shop.field, shop.value).image, QByteArray());
    json.insert("image"_L1, "no base64"_L1);
    QVERIFY(!ChosenLook::fromJson(json, error));
    QVERIFY(error.contains("\"image\""_L1));
}

QTEST_GUILESS_MAIN(PillLookTest)
#include "tst_pilllook.moc"
