// Copied from src/platform/GlobalHotkey.cpp of favdir (https://github.com/rrgmc/favdir), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "platform/gui/GlobalHotkey.h"

namespace highraven
{

namespace
{

// Any other key would no longer reach the program that the user types in.
bool leavesTypingAlone(QKeyCombination key)
{
    return key.keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier) ||
           (key.key() >= Qt::Key_F1 && key.key() <= Qt::Key_F35);
}

} // namespace

GlobalHotkey::GlobalHotkey(std::unique_ptr<Backend> backend, QObject *parent)
    : QObject(parent), m_backend(std::move(backend))
{
    m_backend->activated = [this] { emit activated(); };
}

GlobalHotkey::~GlobalHotkey() = default;

bool GlobalHotkey::setShortcut(const QKeySequence &sequence, QString *error)
{
    if (sequence == m_sequence)
        return true;
    const QKeySequence before = m_sequence;
    if (take(sequence, error))
        return true;
    take(before, nullptr);
    return false;
}

bool GlobalHotkey::take(const QKeySequence &sequence, QString *error)
{
    m_backend->unregisterKey();
    m_sequence = QKeySequence();
    if (sequence.isEmpty())
        return true;
    const QKeyCombination key = sequence[0];
    QString reason;
    if (!leavesTypingAlone(key)) {
#ifdef Q_OS_MACOS
        reason = tr("it needs Command, Option or Control.");
#else
        reason = tr("it needs Ctrl, Alt or Win.");
#endif
    } else if (m_backend->registerKey(key.key(), key.keyboardModifiers(), &reason)) {
        m_sequence = sequence;
        return true;
    }
    if (error)
        *error = tr("The key %1 cannot be used in every program: %2")
                     .arg(sequence.toString(QKeySequence::NativeText), reason);
    return false;
}

} // namespace highraven
