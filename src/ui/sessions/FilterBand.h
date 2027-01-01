#pragma once

#include "ui/data/Texts.h"
#include "ui/rows/RowDrawing.h"

#include <QList>
#include <QWidget>

#include <functional>

class QCheckBox;

namespace highraven
{

// A filter that counts beside the form of a panel's own, in one line that is hard to miss: a name
// and the values as small chips, in the colors of ValueChip. What has no room is a number at the
// end, and the tooltip has all. Off, it is gray, as its filter does not count.
class FilterBand : public QWidget
{
    Q_OBJECT

public:
    explicit FilterBand(QWidget *parent = nullptr);

    // The icon of a value, which shows before its text.
    using FaceOf = std::function<PillFace(const texts::FilterPart &)>;
    void setFilter(const QString &name, const QList<texts::FilterPart> &parts,
                   const FaceOf &faceOf = {});
    // At its right end: whether the filter counts.
    void addSwitch(const QString &name, const QString &toolTip);
    // Without a call of toggled().
    void setOn(bool isOn);
    bool isOn() const { return m_isOn; }
    void setSwitchEnabled(bool isEnabled);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void toggled(bool isOn); // by the user

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void describe();

    QString m_name;
    QList<texts::FilterPart> m_parts;
    QList<PillFace> m_faces; // one for each of them
    QCheckBox *m_switch = nullptr;
    bool m_isOn = true;
};

} // namespace highraven
