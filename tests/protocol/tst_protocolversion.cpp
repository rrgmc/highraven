#include "protocol/ProtocolVersion.h"

#include <QTest>

// Machines are upgraded at different times, so a new version is a decision: it changes here too.
class ProtocolVersionTest : public QObject
{
    Q_OBJECT

private slots:
    void isTheFirst() { QCOMPARE(highraven::protocolVersion(), 1); }
};

QTEST_GUILESS_MAIN(ProtocolVersionTest)
#include "tst_protocolversion.moc"
