// Copied from src/platform/GlobalHotkey_none.cpp of favdir (https://github.com/rrgmc/favdir), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "platform/gui/GlobalHotkey.h"

#include <QCoreApplication>

namespace highraven
{

namespace
{

class NoBackend final : public GlobalHotkey::Backend
{
public:
    bool registerKey(Qt::Key, Qt::KeyboardModifiers, QString *error) override
    {
        *error = GlobalHotkey::tr("High Raven can do that only on Windows and macOS.");
        return false;
    }

    void unregisterKey() override {}
};

} // namespace

std::unique_ptr<GlobalHotkey::Backend> GlobalHotkey::systemBackend()
{
    return std::make_unique<NoBackend>();
}

} // namespace highraven
