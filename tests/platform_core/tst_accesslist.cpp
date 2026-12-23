// Windows only: which owners and access lists count as private, and what is done about the others.
// A test cannot give a file to another account, so those owners are only read from a text.
#include "platform/core/AccessList_windows.h"
#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <windows.h>

#include <aclapi.h>
#include <sddl.h>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

// An account of a Windows that is gone.
const QString kGone = u"S-1-5-21-1111111111-2222222222-3333333333-1001"_s;

const wchar_t *wide(const QString &text)
{
    return reinterpret_cast<const wchar_t *>(text.utf16());
}

// "ME" stands for this user, and "GONE" for that account.
LocalMemory descriptor(QString text)
{
    text.replace(u"ME"_s, filesAccount()).replace(u"GONE"_s, kGone);
    PSECURITY_DESCRIPTOR made = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(wide(text), SDDL_REVISION_1, &made,
                                                              nullptr))
        qFatal("not a descriptor: %s", qPrintable(text));
    return LocalMemory(made);
}

// The whole list, also whether it takes over what the folder above has.
bool setList(const QString &path, const QString &text)
{
    const LocalMemory made = descriptor(text);
    PACL list = nullptr;
    BOOL present = FALSE;
    BOOL defaulted = FALSE;
    GetSecurityDescriptorDacl(made.get(), &present, &list, &defaulted);
    QString native = QDir::toNativeSeparators(path);
    const SECURITY_INFORMATION from = text.contains(u"D:P"_s)
                                          ? PROTECTED_DACL_SECURITY_INFORMATION
                                          : UNPROTECTED_DACL_SECURITY_INFORMATION;
    return SetNamedSecurityInfoW(reinterpret_cast<wchar_t *>(native.data()), SE_FILE_OBJECT,
                                 DACL_SECURITY_INFORMATION | from, nullptr, nullptr, list,
                                 nullptr) == ERROR_SUCCESS;
}

// The owner and the list, for the message of a test that fails.
QByteArray listOf(const QString &path)
{
    constexpr SECURITY_INFORMATION kWhat = OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION;
    const QString native = QDir::toNativeSeparators(path);
    PSECURITY_DESCRIPTOR found = nullptr;
    if (GetNamedSecurityInfoW(wide(native), SE_FILE_OBJECT, kWhat, nullptr, nullptr, nullptr,
                              nullptr, &found) != ERROR_SUCCESS)
        return "not readable";
    const LocalMemory owned(found);
    wchar_t *text = nullptr;
    if (!ConvertSecurityDescriptorToStringSecurityDescriptorW(found, SDDL_REVISION_1, kWhat, &text,
                                                              nullptr))
        return "not readable";
    const LocalMemory ownedText(text);
    return QString::fromWCharArray(text).toUtf8();
}

bool write(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write("text") == 4;
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool link(const QString &from, const QString &to)
{
    return QProcess::execute(u"cmd.exe"_s,
                             {u"/c"_s, u"mklink"_s, u"/J"_s, QDir::toNativeSeparators(from),
                              QDir::toNativeSeparators(to)}) == 0;
}

} // namespace

class AccessListTest : public QObject
{
    Q_OBJECT

private slots:
    void owners_data();
    void owners();
    void lists_data();
    void lists();
    void putsAFolderRight_data();
    void putsAFolderRight();
    void takesWhatWasRestored();
    void leavesWhatOthersCanOpen();
    void saysWhatToDo();
    void putsAListWithoutTheUserRight();
    void followsTheUsersLink();
    void refusesAFile();
};

void AccessListTest::owners_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<OwnerIs>("owner");
    QTest::newRow("this user") << u"O:ME"_s << OwnerIs::Ours;
    QTest::newRow("administrators") << u"O:BA"_s << OwnerIs::Ours; // made by an elevated program
    QTest::newRow("SYSTEM") << u"O:SY"_s << OwnerIs::Ours;
    QTest::newRow("gone") << u"O:GONE"_s << OwnerIs::Unknown;
    QTest::newRow("another service") << u"O:LS"_s << OwnerIs::Another;
    QTest::newRow("a packaged app") << u"O:S-1-15-3-1-2-3-4"_s << OwnerIs::Another;
    QTest::newRow("none") << u"D:P"_s << OwnerIs::Another;
}

void AccessListTest::owners()
{
    QFETCH(const QString, text);
    QFETCH(const OwnerIs, owner);
    QCOMPARE(ownerIs(descriptor(text).get()), owner);
}

void AccessListTest::lists_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<ListIs>("ofFolder");
    QTest::addColumn<ListIs>("ofFile");
    const auto row = [](const char *name, const QString &text, ListIs ofFolder, ListIs ofFile) {
        QTest::newRow(name) << text << ofFolder << ofFile;
    };
    const QString ours = u"(A;OICI;FA;;;ME)(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)"_s;
    row("as we make it", u"D:P"_s + ours, ListIs::Private, ListIs::Private);
    row("from above", u"D:"_s + ours, ListIs::Unfinished, ListIs::Private);
    row("not handed on", u"D:P(A;;FA;;;ME)"_s, ListIs::Unfinished, ListIs::Private);
    row("to files only", u"D:P(A;OI;FA;;;ME)"_s, ListIs::Unfinished, ListIs::Private);
    row("one level only", u"D:P(A;OICINP;FA;;;ME)"_s, ListIs::Unfinished, ListIs::Private);
    row("only handed on", u"D:P(A;OICIIO;FA;;;ME)"_s, ListIs::Unfinished, ListIs::Private);
    row("in two entries", u"D:P(A;;FA;;;ME)(A;OICIIO;GA;;;ME)"_s, ListIs::Private, ListIs::Private);
    row("only to read", u"D:P(A;OICI;FR;;;ME)"_s, ListIs::Unfinished, ListIs::Private);
    row("something taken away", u"D:P(D;;WP;;;WD)"_s + ours, ListIs::Private, ListIs::Private);
    row("empty", u"D:P"_s, ListIs::Unfinished, ListIs::Unfinished);
    row("none", u"D:NO_ACCESS_CONTROL"_s, ListIs::Open, ListIs::Open);
    row("everyone", u"D:P(A;;FR;;;WD)"_s + ours, ListIs::Open, ListIs::Open);
    row("everyone inside", u"D:P(A;OICIIO;GR;;;WD)"_s + ours, ListIs::Open, ListIs::Open);
    row("under a condition", u"D:P(XA;;FA;;;WD;(WIN://NOALLAPPPKG))"_s + ours, ListIs::Open,
        ListIs::Open);
    row("for an object", u"D:P(OA;;FA;00000000-1111-2222-3333-444444444444;;WD)"_s + ours,
        ListIs::Open, ListIs::Open);
    row("gone", u"D:P(A;OICI;FA;;;GONE)"_s + ours, ListIs::Unknown, ListIs::Unknown);
    row("gone, and everyone", u"D:P(A;;FA;;;GONE)(A;;FR;;;WD)"_s, ListIs::Open, ListIs::Open);
    row("a packaged app", u"D:P(A;;FA;;;S-1-15-3-1-2-3-4)"_s + ours, ListIs::Open, ListIs::Open);
}

void AccessListTest::lists()
{
    QFETCH(const QString, text);
    QFETCH(const ListIs, ofFolder);
    QFETCH(const ListIs, ofFile);
    const LocalMemory made = descriptor(text);
    QCOMPARE(listIs(made.get(), true), ofFolder);
    QCOMPARE(listIs(made.get(), false), ofFile);
}

void AccessListTest::putsAFolderRight_data()
{
    QTest::addColumn<QString>("text");
    // The user is in each, or could not make the file below.
    const QString me = u"(A;OICI;FA;;;ME)"_s;
    QTest::newRow("from above") << u"D:"_s + me;
    QTest::newRow("not handed on") << u"D:P(A;;FA;;;ME)"_s;
    QTest::newRow("everyone") << u"D:P(A;OICI;FA;;;WD)"_s + me;
    QTest::newRow("under a condition") << u"D:P(XA;OICI;FA;;;WD;(WIN://NOALLAPPPKG))"_s + me;
    QTest::newRow("gone") << u"D:P(A;OICI;FA;;;GONE)"_s + me;
}

void AccessListTest::putsAFolderRight()
{
    QFETCH(const QString, text);
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"data"_s);
    QVERIFY(QDir().mkpath(path));
    QVERIFY(setList(path, text));
    const QString file = path + u"/file"_s;
    QVERIFY(write(file));
    // Where the folder hands nothing on, Windows gives the file the default list of the sign-in.
    // That differs between computers, and may name others than the user.
    if (!text.contains(u"OICI"_s))
        QVERIFY(setList(file, u"D:(A;;FA;;;ME)"_s));
    QVERIFY(!isPrivate(path));
    QString error;
    QVERIFY2(ensurePrivateFolder(path, &error), qPrintable(error));
    QVERIFY2(isPrivate(path), listOf(path).constData());
    QVERIFY2(isPrivate(file), listOf(file).constData());
    QCOMPARE(read(file), "text");
}

void AccessListTest::takesWhatWasRestored()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"data"_s);
    const QString file = path + u"/more/secret"_s;
    QVERIFY(QDir().mkpath(path + u"/more"_s));
    QVERIFY(write(file));
    // As after "Continue" in the Explorer, which adds the user to the old list.
    const QString restored = u"D:P(A;;FA;;;GONE)(A;;FA;;;SY)(A;;FA;;;ME)"_s;
    for (const QString &each : {file, path + u"/more"_s, path})
        QVERIFY(setList(each, restored));
    QString error;
    QVERIFY2(ensurePrivateFolder(path, &error), qPrintable(error));
    for (const QString &each : {path, path + u"/more"_s, file})
        QVERIFY2(isPrivate(each), qPrintable(each));
    QCOMPARE(read(file), "text");

    // One that was copied back into a folder that is right.
    QVERIFY(setList(file, restored));
    QVERIFY(!isPrivate(file));
    QVERIFY2(claimRestored(file, &error), qPrintable(error));
    QVERIFY(isPrivate(file));
}

// Somebody of this computer can have changed it, so it is not made to look like the user's own.
void AccessListTest::leavesWhatOthersCanOpen()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"data"_s);
    QVERIFY(QDir().mkpath(path));
    QVERIFY(write(path + u"/planted"_s));
    QVERIFY(setList(path + u"/planted"_s, u"D:P(A;;FA;;;WD)"_s));
    QVERIFY(setList(path, u"D:P(A;OICI;FA;;;GONE)(A;OICI;FA;;;ME)"_s));
    QVERIFY(ensurePrivateFolder(path));
    QVERIFY(!isPrivate(path + u"/planted"_s));
    QString error;
    QVERIFY(!claimRestored(path + u"/planted"_s, &error));
    QCOMPARE(error, QString());
}

void AccessListTest::saysWhatToDo()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"shut"_s);
    QVERIFY(QDir().mkpath(path + u"/watcher"_s));
    // "OW" takes the owner's right to look at the list and to change it, so to the test the folders
    // are as those of another account. It leaves the right to delete them.
    const QString shut = u"D:P(A;;FA;;;GONE)(A;;0x110001;;;OW)"_s;
    QVERIFY(setList(path + u"/watcher"_s, shut));
    QVERIFY(setList(path, shut));
    for (const QString &each : {path, path + u"/watcher"_s, path + u"/collector"_s}) {
        QVERIFY(!isPrivate(each));
        QString error;
        QVERIFY2(!ensurePrivateFolder(each, &error), qPrintable(each));
        // The highest that is shut: the others are in it.
        const QString said = u"icacls \"%1\" /setowner"_s.arg(QDir::toNativeSeparators(path));
        QVERIFY2(error.contains(said), qPrintable(error));
        QVERIFY2(error.contains(filesAccount()), qPrintable(error));
    }
}

// Its owner can always change it, and does not need to be on it.
void AccessListTest::putsAListWithoutTheUserRight()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"data"_s);
    QVERIFY(QDir().mkpath(path));
    for (const QString &text : {u"D:P"_s, u"D:P(A;OICI;FA;;;SY)"_s, u"D:P(A;OICI;FA;;;GONE)"_s}) {
        QVERIFY(setList(path, text));
        QVERIFY(!isPrivate(path));
        QString error;
        QVERIFY2(ensurePrivateFolder(path, &error), qPrintable(error));
        QVERIFY(isPrivate(path));
        QVERIFY(write(path + u"/file"_s));
    }
}

void AccessListTest::followsTheUsersLink()
{
    const QTemporaryDir folder;
    const QString real = folder.filePath(u"real"_s);
    const QString linked = folder.filePath(u"link"_s);
    QVERIFY(QDir().mkpath(real));
    QVERIFY(link(linked, real));
    QVERIFY(!isPrivate(linked));
    QString error;
    QVERIFY2(ensurePrivateFolder(linked, &error), qPrintable(error));
    QVERIFY(isPrivate(linked));
    QVERIFY(isPrivate(real));
    // A root that is a link, as for a whole profile on another disk.
    QVERIFY2(ensurePrivateFolder(linked + u"/watcher"_s, &error), qPrintable(error));
    QVERIFY(isPrivate(real + u"/watcher"_s));
    QVERIFY(QDir().rmdir(linked));
}

void AccessListTest::refusesAFile()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"file"_s);
    QVERIFY(write(path));
    QVERIFY(makePrivate(path));
    QString error;
    QVERIFY(!ensurePrivateFolder(path, &error));
    QVERIFY2(error.contains(u"file"_s), qPrintable(error));
}

QTEST_GUILESS_MAIN(AccessListTest)
#include "tst_accesslist.moc"
