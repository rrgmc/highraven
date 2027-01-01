// The registry of panel types, and the panels that stand in for missing ones.
#include "FakePanels.h"

#include <QGuiApplication>
#include <QLabel>
#include <QTest>

using namespace highraven;

class PanelRegistryTest : public QObject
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
        QGuiApplication::setApplicationDisplayName("High Raven"); // as the app does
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
        QVERIFY2(
            text->text().contains("This version of High Raven has no panel of the type \"gamma\"."),
            qPrintable(text->text()));
    }
};

QTEST_MAIN(PanelRegistryTest)
#include "tst_panelregistry.moc"
