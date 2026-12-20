// The registry of panel types, and the panels that stand in for missing ones.
#include "FakePanels.h"
#include "RealPanels.h"
#include "ui/style/Icons.h"

#include <QLabel>
#include <QTest>

using namespace highraven;

class PanelsTest : public QObject
{
    Q_OBJECT

private slots:
    void registry()
    {
        PanelRegistry registry;
        addFakePanels(registry);
        QCOMPARE(registry.types().size(), std::size_t(2));
        QCOMPARE(registry.types()[0]->id(), QStringLiteral("alpha"));
        QVERIFY(registry.contains("beta"));
        QVERIFY(!registry.contains("gamma"));
        QCOMPARE(registry.type("beta").name(), QStringLiteral("Beta"));

        // A second one with the same ID takes the place of the first.
        registry.add(std::make_unique<FakePanelType>(QStringLiteral("alpha")));
        QCOMPARE(registry.types().size(), std::size_t(2));
        QCOMPARE(registry.types()[0]->id(), QStringLiteral("alpha"));
    }

    void unknownKeepsItsSettings()
    {
        const PanelRegistry registry;
        const PanelType &type = registry.type("gamma");
        QCOMPARE(&type, &registry.type("gamma"));
        QCOMPARE(type.id(), QStringLiteral("gamma"));
        QVERIFY(registry.types().empty()); // not offered

        const std::unique_ptr<PanelWidget> widget(type.createWidget(nullptr));
        const QJsonObject settings{{"anything", QJsonObject{{"at", "all"}}}};
        widget->setSettings(settings);
        QCOMPARE(widget->settings(), settings);
        auto *text = widget->findChild<QLabel *>("messageText");
        QVERIFY(text);
        QVERIFY(text->text().contains("gamma"));
    }

    // The IDs are in the saved dashboards, so they never change.
    void realPanels()
    {
        const testing::RealPanels panels;
        QStringList ids;
        for (const PanelType *type : panels.registry.types()) {
            ids << type->id();
            QVERIFY(!type->name().isEmpty());
            QVERIFY(!type->icon().isNull());
        }
        QCOMPARE(ids, (QStringList{"sessions", "activity", "notifications", "hours"}));
    }

    // Sharp on a screen with a scale, and with nothing around the shape.
    void icons()
    {
        const QIcon icon = icons::icon(icons::Icon::Plus);
        const QPixmap pixmap = icon.pixmap(QSize(16, 16), 2.0);
        QCOMPARE(pixmap.size(), QSize(32, 32));
        const QImage image = pixmap.toImage();
        QCOMPARE(image.pixelColor(1, 1).alpha(), 0);
        QVERIFY(image.pixelColor(16, 16).alpha() > 0);

        QVERIFY(icons::isColourDot(icons::colourDot(Qt::red)));
        QVERIFY(!icons::isColourDot(icon));
        QVERIFY(icons::colourDot({}).isNull());
    }
};

QTEST_MAIN(PanelsTest)
#include "tst_panels.moc"
