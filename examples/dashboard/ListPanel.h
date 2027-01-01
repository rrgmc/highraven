#pragma once

#include "dashboard/panels/PanelType.h"

class QLineEdit;
class QListWidget;
class QPushButton;

namespace example
{

// A list whose entries the user adds and removes. Its header and its tab can show how many it has.
class ListPanelType : public highraven::PanelType
{
public:
    QString id() const override;
    QString name() const override;
    QString description() const override;
    QIcon icon() const override;
    QJsonObject defaultSettings() const override;
    highraven::PanelWidget *createWidget(QWidget *parent) const override;
};

class ListPanel : public highraven::PanelWidget
{
    Q_OBJECT

public:
    explicit ListPanel(QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_settings; }

    // In the header.
    QString counts() const override;
    // On the tab, when the user asks for it in the menu of the tab.
    std::optional<int> itemCount() const override;

    // Through these DashboardPage finds the panel that shows an item, and goes to it. Here an item
    // is the text of an entry.
    bool hasItem(const QString &item) const override;
    void showItem(const QString &item) override;

private:
    void addEntry();
    void removeEntry();
    void entriesChanged();

    QListWidget *m_list = nullptr;
    QLineEdit *m_new = nullptr;
    QPushButton *m_remove = nullptr;
    QJsonObject m_settings;
};

} // namespace example
