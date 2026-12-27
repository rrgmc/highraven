// The cases of the session layouts that the phone apps share (tests/cases/README.md): the choices
// as a file has them, those for the rows of all lists, and which pills the sessions of a list have.
#include "protocol/Account.h"
#include "protocol/Json.h"
#include "support/SharedCases.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/SessionListModel.h"
#include "ui/data/SessionLook.h"

#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

// What `json` has of the keys that the case names.
QJsonObject named(const QJsonObject &json, QLatin1StringView part)
{
    QJsonObject found;
    const QStringList keys = caseExpected()[part].toObject().keys();
    for (const QString &key : keys)
        found.insert(key, json.value(key)); // nothing, when it has none
    return found;
}

// Reads what the case has under `input`, changes it, and writes it again.
template <typename Look>
void readAndWrite(QLatin1StringView input)
{
    const QJsonObject stored = caseInput().value(input).toObject();
    Look look = Look::fromJson(stored);
    const QJsonObject change = caseInput().value("change"_L1).toObject();
    if (!change.isEmpty()) {
        QJsonObject changed = look.toJson();
        for (auto one = change.begin(); one != change.end(); ++one)
            changed.insert(one.key(), one.value());
        look = Look::fromJson(changed);
    }
    COMPARE_WITH_CASE((QJsonObject{{"shown"_L1, named(look.toJson(), "shown"_L1)},
                                   {"written"_L1, named(look.toJson(stored), "written"_L1)}}));
}

} // namespace

class LookCasesTest : public QObject
{
    Q_OBJECT

private slots:
    void readsAndWritesChoices_data()
    {
        addSharedCases(u"look.json"_s, {u"choices"_s}, {u"change"_s});
    }

    void readsAndWritesChoices() { readAndWrite<SessionLook>("choices"_L1); }

    void readsAndWritesRows_data() { addSharedCases(u"rows.json"_s, {u"rows"_s}, {u"change"_s}); }
    void readsAndWritesRows() { readAndWrite<RowsLook>("rows"_L1); }

    void choosesPills_data()
    {
        addSharedCases(u"pills.json"_s, {u"now"_s, u"settings"_s, u"choices"_s, u"sessions"_s},
                       {u"accounts"_s});
    }

    void choosesPills()
    {
        const QJsonObject input = caseInput();
        const Time now = timeFromText(input.value("now"_L1).toString());
        QVERIFY(isSet(now));
        QHash<QString, SessionPointer> sessions;
        const QJsonArray given = input.value("sessions"_L1).toArray();
        for (const auto &value : given) {
            const Session session = Session::fromJson(value.toObject());
            sessions.insert(session.id,
                            std::make_shared<const KnownSession>(KnownSession{session}));
        }
        const auto settings = SessionListSettings::fromJson(input.value("settings"_L1).toObject());
        SessionRows shown = rowsOf(sessions, {}, settings, {}, now);
        takeFields(shown, SessionLook::fromJson(input.value("choices"_L1).toObject()),
                   settings.group, fromJsonArray<Account>(input.value("accounts"_L1).toArray()));
        QJsonObject pills;
        for (const SessionRow &row : shown.rows) {
            if (row.isGroup)
                continue;
            QJsonArray ofRow;
            for (const SessionField &field : row.fields)
                ofRow.append((field.isIcon ? u"icon:"_s : QString()) + toText(field.level));
            pills.insert(row.key, ofRow);
        }
        COMPARE_WITH_CASE(pills);
    }
};

QTEST_GUILESS_MAIN(LookCasesTest)
#include "tst_lookcases.moc"
