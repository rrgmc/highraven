#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QJsonValue>
#include <QList>
#include <QString>

#include <memory>
#include <optional>

namespace highraven
{

// Where the parts of a JSON text are, so that one of them can be changed and every other byte stays
// as its owner wrote it: the order, the spaces, the line breaks. QJsonDocument keeps none of that.
struct JsonNode {
    enum class Kind { Object, Array, Other };
    struct Member;

    Kind kind = Kind::Other;
    qsizetype begin = 0;
    qsizetype end = 0;     // after its last character
    QList<Member> members; // of an object, or the items of an array, which have no name
};
struct JsonNode::Member {
    QString name;
    qsizetype begin = 0; // of the name, or of the item
    JsonNode value;
};

// A JSON text to edit. After an edit, every node that was taken from it before is worthless: ask
// for root() again.
class JsonText
{
public:
    // Says why `text` is no valid JSON in errorString(), and has no root then.
    explicit JsonText(const QByteArray &text);

    bool isValid() const { return m_error.isEmpty(); }
    QString errorString() const { return m_error; }
    const QByteArray &text() const { return m_text; }
    const JsonNode &root() const { return m_root; }
    QJsonValue valueOf(const JsonNode &node) const;

    // Adds a value after the last one, laid out as the text around it. `json` is compact, and keeps
    // its order. `name` is for an object's new member.
    void append(const JsonNode &container, const QByteArray &json, const QString &name = {});
    void replace(const JsonNode &node, const QByteArray &json);
    // Takes out one member or item, with its comma and the space around it.
    void remove(const JsonNode &container, qsizetype index);

private:
    void parse();
    void setText(QByteArray text);
    QByteArray laidOut(const QByteArray &json, int depth) const;
    int depthOf(const JsonNode &node) const;

    QByteArray m_text;
    QString m_error;
    JsonNode m_root;
    QByteArray m_newline; // as the text has it, or empty when all of it is one line
    QByteArray m_indent;  // of one level
};

} // namespace highraven
