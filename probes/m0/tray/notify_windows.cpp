#include "notify.h"

#include <QCoreApplication>
#include <QDir>

#include <windows.h>
#include <shobjidl.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.h>

using namespace winrt::Windows::UI::Notifications;

namespace {
constexpr wchar_t kAppId[] = L"HighRaven.M0Tray";

void setValue(const std::wstring &key, const wchar_t *name, const std::wstring &value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, value.c_str(), DWORD((value.size() + 1) * sizeof(wchar_t)));
}

class WindowsNotifier : public Notifier {
public:
    WindowsNotifier() {
        // The name must be there before the first toast. The click opens a highraven-m0: address.
        setValue(std::wstring(L"Software\\Classes\\AppUserModelId\\") + kAppId, L"DisplayName", L"High Raven M0");
        const std::wstring exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
        setValue(L"Software\\Classes\\highraven-m0", nullptr, L"URL:High Raven M0");
        setValue(L"Software\\Classes\\highraven-m0", L"URL Protocol", L"");
        setValue(L"Software\\Classes\\highraven-m0\\shell\\open\\command", nullptr, L"\"" + exe + L"\" \"%1\"");
        SetCurrentProcessExplicitAppUserModelID(kAppId);
    }
    void show(const QString &session, const QString &title, const QString &body) override {
        try {
            winrt::Windows::Data::Xml::Dom::XmlDocument xml;
            xml.LoadXml(QString("<toast activationType=\"protocol\" launch=\"highraven-m0:session/%1\"><visual><binding template=\"ToastGeneric\">"
                                "<text>%2</text><text>%3</text></binding></visual></toast>")
                            .arg(session.toHtmlEscaped(), title.toHtmlEscaped(), body.toHtmlEscaped()).toStdWString());
            ToastNotificationManager::CreateToastNotifier(kAppId).Show(ToastNotification(xml));
        } catch (const winrt::hresult_error &e) {
            log("Show failed: " + QString::fromWCharArray(e.message().c_str()));
        }
    }
    QString status() override {
        try {
            switch (ToastNotificationManager::CreateToastNotifier(kAppId).Setting()) {
            case NotificationSetting::Enabled: return "on";
            case NotificationSetting::DisabledForApplication: return "turned off for this app";
            case NotificationSetting::DisabledForUser: return "turned off for this user";
            default: return "turned off by a policy or the manifest";
            }
        } catch (const winrt::hresult_error &e) {
            return "unknown: " + QString::fromWCharArray(e.message().c_str());
        }
    }
};
} // namespace

std::unique_ptr<Notifier> makeNotifier() { return std::make_unique<WindowsNotifier>(); }
void allowForeground(qint64 pid) { AllowSetForegroundWindow(DWORD(pid)); }
