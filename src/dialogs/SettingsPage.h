#pragma once

#include <QList>
#include <QString>
#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QToolButton;
class QVBoxLayout;

namespace highraven
{

class SettingsCard;

// A page of a settings window (PagedDialog): cards with a heading each, and below them "More
// options", folded, for what few people change. It says how many of those differ from how they
// come, so that nothing is changed out of sight.
class SettingsPage : public QWidget
{
    Q_OBJECT

public:
    // `about` is a text above all cards, which may be empty.
    explicit SettingsPage(const QString &about = {}, QWidget *parent = nullptr);

    // A text of the page itself, below what is there.
    QLabel *addText(const QString &name, const QString &text = {});
    // The heading may be empty. `about` is a text between it and the card.
    SettingsCard *addCard(const QString &heading = {}, const QString &about = {});
    // One under "More options", which is there from the first of these on.
    SettingsCard *addMore(const QString &heading = {}, const QString &about = {});
    // A setting under "More options": says whether it differs from how it comes.
    void addChange(const std::function<bool()> &isChanged) { m_changes.append(isChanged); }
    // Counts them again, after the settings were filled in.
    void countChanges();

    bool isMoreOpen() const;
    void openMore(bool isOpen);
    // Opens "More options" when `field` is there, so that it can be seen.
    void reveal(const QWidget *field);

private:
    SettingsCard *makeCard(QWidget *parent, QVBoxLayout *column, const QString &heading,
                           const QString &about);

    QVBoxLayout *m_cards = nullptr;
    QToolButton *m_moreButton = nullptr; // null without any
    QWidget *m_more = nullptr;
    QVBoxLayout *m_moreCards = nullptr;
    QList<std::function<bool()>> m_changes;
};

// The settings that belong together, a row for each: its name at the left and the field at the
// right, with a line between the rows. A row that hides takes its line with it, and a card without
// a row its heading.
class SettingsCard : public QWidget
{
    Q_OBJECT

public:
    SettingsCard(const QString &heading, const QString &about, QWidget *parent);

    // `field` gets this card as its parent. One that takes all the room there is, as a line of
    // text, stands beside its name; others stand at the right end.
    QLabel *addRow(const QString &name, QWidget *field);
    void addRow(QWidget *whole);
    QCheckBox *addSwitch(const QString &name, const QString &text, bool isOn = false);
    QComboBox *addChoice(const QString &name, const QString &text);
    QLabel *addText(const QString &name, const QString &text = {});

    // Shows or hides the row that `field` is in.
    void setRowVisible(QWidget *field, bool isVisible);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Row {
        QWidget *whole;
        QWidget *line;
    };
    void showLines();

    QWidget *m_card = nullptr;
    QVBoxLayout *m_column = nullptr;
    QList<Row> m_rows;
};

} // namespace highraven
