#pragma once

#include "dashboard/panels/PanelType.h"

class QPlainTextEdit;

namespace example
{

// A note: a text that is edited in its place. The type is one object for the whole program, and
// makes a widget for each panel.
class NotePanelType : public highraven::PanelType
{
public:
    QString id() const override;
    QString name() const override;
    QString description() const override;
    QIcon icon() const override;
    highraven::PanelWidget *createWidget(QWidget *parent) const override;
};

class NotePanel : public highraven::PanelWidget
{
    Q_OBJECT

public:
    explicit NotePanel(QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_settings; }

private:
    void textChanged();

    QPlainTextEdit *m_text = nullptr;
    // The whole object, so that the keys of a later version stay in the file.
    QJsonObject m_settings;
};

} // namespace example
