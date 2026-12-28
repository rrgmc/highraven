#pragma once

#include "protocol/PillLook.h"
#include "ui/data/CollectorData.h"
#include "ui/data/SessionListModel.h"

#include <QDialog>
#include <QList>
#include <QMap>
#include <QTimer>

#include <memory>
#include <optional>
#include <utility>
#include <vector>

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;

namespace highraven
{

class PillLookEditor;

// The looks of all pills (docs/pills.md): every agent, project, machine and account that a session
// has or that has a look, each with its pill as it will be. OK gives the collector those that were
// changed. On a secondary it only shows them, and says where they are changed.
class PillsDialog : public QDialog
{
    Q_OBJECT

public:
    // `first`: those that it was asked for. One is selected, and several, which are those of one
    // session, come first in the list.
    explicit PillsDialog(CollectorData &collector, std::vector<SessionField> first = {},
                         QWidget *parent = nullptr);

    void select(const SessionField &field);

protected:
    void showEvent(QShowEvent *event) override;

private:
    using Key = std::pair<QString, QString>; // as PillLooks has them: "machine", "laptop"
    struct Row {
        QString text;
        std::optional<SessionField> field; // none of a heading
        bool isOld = false;                // a project that only a search shows

        bool operator==(const Row &) const = default;
    };

    std::vector<Row> rows() const;
    void fill();
    void filter();
    void showLooks();
    void showCurrent();
    void update();
    void change();
    void save();
    void saved(const Key &key, const QString &error);
    void startOver();
    void say(const QString &text);
    // Of a project on this computer, or empty.
    QString folderOf(const SessionField &field) const;
    static Key keyOf(const SessionField &field);

    CollectorData &m_data;
    const std::vector<SessionField> m_first;
    QString m_collector;                     // whose looks these are
    std::shared_ptr<void> m_archived;        // their projects and accounts have pills too
    std::vector<Row> m_rows;                 // of the list
    QMap<Key, PillLook> m_drafts;            // what was changed, and is not at the collector yet
    PillLooks m_shown;                       // the collector's, with the drafts
    int m_round = 0;                         // of saving
    int m_waiting = 0;                       // for this many answers
    QList<std::pair<Key, QString>> m_failed; // with why
    QTimer m_refresh;
    QLineEdit *m_search = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_none = nullptr; // why the list is empty
    PillLookEditor *m_editor = nullptr;
    QLabel *m_copied = nullptr; // why nothing can be changed
    QLabel *m_problem = nullptr;
    QPushButton *m_ok = nullptr;
};

} // namespace highraven
