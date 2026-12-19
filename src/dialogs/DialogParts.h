#pragma once

#include <QString>

class QDialog;
class QLabel;
class QTreeWidget;
class QWidget;

// What the dialogs of this folder share.
namespace highraven::dialogs
{

// A paragraph that wraps, and that never takes a name from the network for markup.
QLabel *makeText(QWidget *parent, const QString &name, const QString &text = {});

// A list with a column for the name, which takes the room that is left, and others.
QTreeWidget *makeList(QWidget *parent, const QString &name, const QStringList &columns);

// The number that two people compare, large.
QLabel *makeNumber(QWidget *parent);

// A name for the middle of a sentence. They can have 64 characters, and no space to wrap at.
QString shortName(const QWidget *widget, const QString &name);

// Makes the dialog as high as its text needs at this width. After a text has changed.
void fit(QDialog *dialog);

} // namespace highraven::dialogs
