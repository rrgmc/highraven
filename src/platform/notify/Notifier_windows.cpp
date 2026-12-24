#include "platform/notify/Notifier.h"

#include "platform/core/Programs.h"
#include "platform/notify/ToastSetup.h"

#include <windows.h>

#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.h>

namespace highraven
{

using namespace winrt::Windows::UI::Notifications;

namespace
{

// Toasts through WinRT. Nothing is registered before the first one, so a UI that never shows any
// leaves no trace.
class ToastNotifications : public Notifier
{
public:
    bool show(const Notice &notice, const QString &name, QString *error) override
    {
        enterApartment();
        if (!m_registered &&
            !toast::registerApp(*m_registry, programFile(QStringLiteral("highraven")), error))
            return false;
        m_registered = true;
        try {
            winrt::Windows::Data::Xml::Dom::XmlDocument xml;
            xml.LoadXml(toast::xml(notice, picture(notice)).toStdWString());
            const ToastNotification shown(xml);
            shown.Tag(toast::tag(name).toStdWString());
            shown.Group(toast::kGroup.toStdWString());
            notifier().Show(shown);
            return true;
        } catch (const winrt::hresult_error &e) {
            if (error)
                *error = QString::fromWCharArray(e.message().c_str());
            return false;
        }
    }

    // Each by itself: Windows may throw for one that is not there any more.
    void withdraw(const QStringList &names) override
    {
        enterApartment();
        for (const QString &name : names) {
            try {
                ToastNotificationManager::History().Remove(toast::tag(name).toStdWString(),
                                                           toast::kGroup.toStdWString(),
                                                           toast::kAppId.toStdWString());
            } catch (const winrt::hresult_error &) {
            }
        }
    }

    Setting setting() override
    {
        enterApartment();
        try {
            return notifier().Setting() == NotificationSetting::Enabled ? Setting::On
                                                                        : Setting::Off;
        } catch (const winrt::hresult_error &) {
            return Setting::Unknown; // as before the first toast of an app ID
        }
    }

private:
    static winrt::Windows::UI::Notifications::ToastNotifier notifier()
    {
        return ToastNotificationManager::CreateToastNotifier(toast::kAppId.toStdWString());
    }

    void enterApartment()
    {
        if (m_entered)
            return;
        m_entered = true;
        try {
            winrt::init_apartment();
        } catch (const winrt::hresult_error &) {
            // The thread is in one of another kind, which does as well.
        }
    }

    const std::unique_ptr<UserRegistry> m_registry = systemRegistry();
    bool m_registered = false;
    bool m_entered = false;
};

} // namespace

std::unique_ptr<Notifier> makeNotifier()
{
    return std::make_unique<ToastNotifications>();
}

} // namespace highraven
