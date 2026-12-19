#pragma once

#include "platform/gui/TrayIcon.h"

#include <QIcon>
#include <QMenu>

namespace highraven::testing
{

// A taskbar that only a test sees.
struct FakeTrayPlace {
    class Icon : public TrayIcon
    {
    public:
        explicit Icon(FakeTrayPlace &place) : m_place(place) { place.icon = this; }
        ~Icon() override { m_place.icon = nullptr; }
        void setIcon(const QIcon &) override { ++pictures; }
        void setToolTip(const QString &text) override { toolTip = text; }

        int pictures = 0;
        QString toolTip;

    private:
        FakeTrayPlace &m_place;
    };

    TrayPlace place()
    {
        TrayPlace place;
        place.isAvailable = [this] {
            ++looks;
            return isThere;
        };
        place.show = [this](const QIcon &, QMenu *) -> std::unique_ptr<TrayIcon> {
            return std::make_unique<Icon>(*this);
        };
        return place;
    }

    bool isThere = true;
    int looks = 0;
    Icon *icon = nullptr; // the one that shows
};

} // namespace highraven::testing
