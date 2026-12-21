// The strip of a notification: what it holds, not how it looks (highraven_pictures draws it).
#include "ui/rows/NoticeStrip.h"

#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

Notice sample()
{
    Notice notice;
    notice.id = 35;
    notice.kind = u"ci_failed"_s;
    notice.status.kind = SessionStatus::Kind::PullBlocked;
    notice.project = u"example/web"_s;
    notice.machine = u"laptop"_s;
    return notice;
}

NoticeStrip::Look look(qreal scale)
{
    NoticeStrip::Look look;
    look.scale = scale;
    return look;
}

// How far from the left something is painted.
int paintedWidth(const QImage &image)
{
    int right = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = right; x < image.width(); ++x)
            if (qAlpha(image.pixel(x, y)) > 0)
                right = x + 1;
    return right;
}

} // namespace

class NoticeStripTest : public QObject
{
    Q_OBJECT

private slots:
    void isAsWideAsAsked();
    void growsWithWhatItSays();
    void drawsNothingWithoutAStatusOrAPlace();
    void goesRoundAFewFiles();
};

void NoticeStripTest::isAsWideAsAsked()
{
    const QImage image = NoticeStrip::draw(sample(), look(2));
    QCOMPARE(image.width(), 720);
    QCOMPARE(image.devicePixelRatio(), 2.0);
    QVERIFY(image.height() > 20);
    // The parts stay at the left, so that a system that stretches it keeps their size.
    QVERIFY(paintedWidth(image) < image.width());
}

void NoticeStripTest::growsWithWhatItSays()
{
    Notice bare = sample();
    bare.machine.clear();
    QVERIFY(paintedWidth(NoticeStrip::draw(bare, look(1))) <
            paintedWidth(NoticeStrip::draw(sample(), look(1))));
}

void NoticeStripTest::drawsNothingWithoutAStatusOrAPlace()
{
    Notice notice;
    notice.kind = u"some_new_kind"_s;
    QVERIFY(NoticeStrip::draw(notice, look(1)).isNull());
    // A kind that it knows has a badge of its own.
    notice.kind = u"main_away"_s;
    QVERIFY(!NoticeStrip::draw(notice, look(1)).isNull());
}

void NoticeStripTest::goesRoundAFewFiles()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Notice notice = sample();
    const QString first = NoticeStrip::write(dir.path(), notice, look(1));
    QCOMPARE(QFileInfo(first).fileName(), u"strip-3.png"_s);
    QVERIFY(!QImage(first).isNull());
    notice.id += NoticeStrip::kFiles;
    QCOMPARE(NoticeStrip::write(dir.path(), notice, look(1)), first);
}

QTEST_MAIN(NoticeStripTest)
#include "tst_noticestrip.moc"
