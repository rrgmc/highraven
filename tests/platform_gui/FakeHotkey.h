#pragma once

#include "platform/gui/GlobalHotkey.h"

namespace highraven::testing
{

// The keys of a system that only a test sees.
struct FakeHotkeys {
    class Backend : public GlobalHotkey::Backend
    {
    public:
        explicit Backend(FakeHotkeys &keys) : m_keys(keys) { keys.backend = this; }
        ~Backend() override
        {
            m_keys.backend = nullptr;
            m_keys.taken = {};
        }
        bool registerKey(Qt::Key key, Qt::KeyboardModifiers modifiers, QString *error) override
        {
            const QKeySequence wanted(QKeyCombination(modifiers, key));
            if (wanted == m_keys.ofAnother) {
                *error = QStringLiteral("another program already uses it.");
                return false;
            }
            m_keys.taken = wanted;
            return true;
        }
        void unregisterKey() override { m_keys.taken = {}; }

    private:
        FakeHotkeys &m_keys;
    };

    std::unique_ptr<GlobalHotkey> hotkey()
    {
        return std::make_unique<GlobalHotkey>(std::make_unique<Backend>(*this));
    }
    void press() const { backend->activated(); }

    QKeySequence ofAnother;
    QKeySequence taken;
    Backend *backend = nullptr;
};

} // namespace highraven::testing
