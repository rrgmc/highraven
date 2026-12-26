// The cases of the notifications that the phone apps share (tests/cases/README.md): their text, and
// the initials and the color of a project without an icon.
#include "protocol/NoticeText.h"
#include "support/SharedCases.h"
#include "ui/rows/NoticePicture.h"

#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

class NoticeCasesTest : public QObject
{
    Q_OBJECT

private slots:
    void saysWhatItIsAbout_data()
    {
        addSharedCases(u"notice.json"_s, {u"notice"_s, u"shows_status"_s});
    }

    void saysWhatItIsAbout()
    {
        const Notice notice = Notice::fromJson(caseInput()["notice"_L1].toObject());
        const NoticeLines lines = noticeLines(notice, caseInput()["shows_status"_L1].toBool());
        QJsonObject actual{
            {"title"_L1, lines.title}, {"subtitle"_L1, lines.subtitle}, {"text"_L1, lines.text}};
        if (!notice.project.isEmpty()) {
            actual.insert("initials"_L1, NoticePicture::initials(notice.project));
            actual.insert("color"_L1, NoticePicture::projectColor(notice.project).name());
        }
        COMPARE_WITH_CASE(actual);
    }
};

QTEST_MAIN(NoticeCasesTest)
#include "tst_noticecases.moc"
