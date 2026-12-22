#pragma once

#include <QLabel>

namespace highraven
{

// A QR code, dark on light in every theme, with the light margin that it needs. A label with a
// picture, so that a screen reader takes it for one and reads its accessible name.
class QrCodeLabel : public QLabel
{
    Q_OBJECT

public:
    explicit QrCodeLabel(QWidget *parent = nullptr);

    // Shows nothing for an empty text, or one that is too long for a code.
    void setCode(const QString &text);
    bool hasCode() const { return !pixmap().isNull(); }

protected:
    bool event(QEvent *event) override;

private:
    void draw();

    QString m_text;
};

} // namespace highraven
