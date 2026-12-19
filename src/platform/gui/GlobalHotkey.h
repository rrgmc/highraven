// Copied from src/platform/GlobalHotkey.h of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#pragma once

#include <QKeySequence>
#include <QObject>

#include <functional>
#include <memory>

namespace highraven
{

// A key that works in every program. Windows uses RegisterHotKey, macOS the Carbon hot key API,
// which needs no permission. On Linux there is none.
class GlobalHotkey : public QObject
{
    Q_OBJECT

public:
    // The part for one system. A test has one of its own.
    class Backend
    {
    public:
        virtual ~Backend() = default;
        virtual bool registerKey(Qt::Key key, Qt::KeyboardModifiers modifiers, QString *error) = 0;
        virtual void unregisterKey() = 0;

        std::function<void()> activated;
    };
    static std::unique_ptr<Backend> systemBackend();

    explicit GlobalHotkey(std::unique_ptr<Backend> backend = systemBackend(),
                          QObject *parent = nullptr);
    ~GlobalHotkey() override;

    // In place of the one there is; an empty one only removes that. When the system refuses the
    // key, such as one that another program has, the earlier one stays.
    bool setShortcut(const QKeySequence &sequence, QString *error = nullptr);
    QKeySequence shortcut() const { return m_sequence; }

signals:
    void activated();

private:
    bool take(const QKeySequence &sequence, QString *error);

    std::unique_ptr<Backend> m_backend;
    QKeySequence m_sequence;
};

} // namespace highraven
