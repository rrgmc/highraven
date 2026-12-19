#include "reporter/JsonText.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

namespace highraven
{

namespace
{

bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

qsizetype skipSpace(const QByteArray &text, qsizetype place)
{
    while (place < text.size() && isSpace(text[place]))
        ++place;
    return place;
}

// The place after the string that begins at `place`.
qsizetype stringEnd(const QByteArray &text, qsizetype place)
{
    for (++place; text[place] != '"'; ++place) {
        if (text[place] == '\\')
            ++place;
    }
    return place + 1;
}

QJsonValue valueOfText(const QByteArray &json)
{
    return QJsonDocument::fromJson('[' + json + ']').array().at(0);
}

QByteArray quoted(const QString &text)
{
    return QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact).chopped(1).sliced(1);
}

// Finds the parts of a text that is known to be valid.
JsonNode readNode(const QByteArray &text, qsizetype place)
{
    JsonNode node;
    node.begin = place;
    const char first = text[place];
    if (first == '"') {
        node.end = stringEnd(text, place);
        return node;
    }
    if (first != '{' && first != '[') {
        while (place < text.size() && !isSpace(text[place]) && text[place] != ',' &&
               text[place] != '}' && text[place] != ']')
            ++place;
        node.end = place;
        return node;
    }
    node.kind = first == '{' ? JsonNode::Kind::Object : JsonNode::Kind::Array;
    place = skipSpace(text, place + 1);
    while (text[place] != '}' && text[place] != ']') {
        JsonNode::Member member;
        member.begin = place;
        if (node.kind == JsonNode::Kind::Object) {
            const qsizetype end = stringEnd(text, place);
            member.name = valueOfText(text.sliced(place, end - place)).toString();
            place = skipSpace(text, skipSpace(text, end) + 1); // after the colon
        }
        member.value = readNode(text, place);
        place = skipSpace(text, member.value.end);
        node.members.append(member);
        if (text[place] == ',')
            place = skipSpace(text, place + 1);
    }
    node.end = place + 1;
    return node;
}

// How many objects and arrays hold the one that begins at `begin`.
int depthIn(const JsonNode &node, qsizetype begin)
{
    for (const JsonNode::Member &member : node.members) {
        if (begin >= member.value.begin && begin < member.value.end)
            return 1 + depthIn(member.value, begin);
    }
    return 0;
}

} // namespace

JsonText::JsonText(const QByteArray &text)
{
    setText(text);
}

void JsonText::setText(QByteArray text)
{
    m_text = std::move(text);
    parse();
}

void JsonText::parse()
{
    m_error.clear();
    m_root = {};
    // A mark of the byte order stays in the text, and belongs to no node.
    const qsizetype start = m_text.startsWith("\xEF\xBB\xBF") ? 3 : 0;
    QJsonParseError error;
    QJsonDocument::fromJson(m_text.sliced(start), &error);
    if (error.error != QJsonParseError::NoError) {
        m_error = QStringLiteral("%1 at character %2").arg(error.errorString()).arg(error.offset);
        return;
    }
    m_root = readNode(m_text, skipSpace(m_text, start));

    // The layout is that of the first member.
    m_newline.clear();
    m_indent = QByteArrayLiteral("  ");
    if (const qsizetype line = m_text.indexOf('\n'); line >= 0) {
        m_newline = line > 0 && m_text[line - 1] == '\r' ? "\r\n" : "\n";
        if (!m_root.members.isEmpty()) {
            const qsizetype first = m_root.members.first().begin;
            const qsizetype before = m_text.lastIndexOf('\n', first) + 1;
            if (before > m_root.begin && before < first)
                m_indent = m_text.sliced(before, first - before);
        }
    }
}

QJsonValue JsonText::valueOf(const JsonNode &node) const
{
    return valueOfText(m_text.sliced(node.begin, node.end - node.begin));
}

int JsonText::depthOf(const JsonNode &node) const
{
    return node.begin == m_root.begin ? 0 : depthIn(m_root, node.begin);
}

// Breaks compact JSON into lines, as the value of something at `depth`.
QByteArray JsonText::laidOut(const QByteArray &json, int depth) const
{
    if (m_newline.isEmpty())
        return json;
    QByteArray result;
    for (qsizetype i = 0; i < json.size(); ++i) {
        const char c = json[i];
        if (c == '"') {
            const qsizetype end = stringEnd(json, i);
            result += json.sliced(i, end - i);
            i = end - 1;
        } else if (c == '{' || c == '[') {
            result += c;
            if (json[i + 1] == '}' || json[i + 1] == ']')
                result += json[++i];
            else
                result += m_newline + m_indent.repeated(++depth);
        } else if (c == '}' || c == ']') {
            result += m_newline + m_indent.repeated(--depth) + c;
        } else if (c == ',') {
            result += c + m_newline + m_indent.repeated(depth);
        } else {
            result += c;
            if (c == ':')
                result += ' ';
        }
    }
    return result;
}

void JsonText::append(const JsonNode &container, const QByteArray &json, const QString &name)
{
    const int depth = depthOf(container) + 1;
    const QByteArray line =
        m_newline.isEmpty() ? QByteArray() : m_newline + m_indent.repeated(depth);
    QByteArray added = line;
    if (container.kind == JsonNode::Kind::Object)
        added += quoted(name) + (m_newline.isEmpty() ? ":" : ": ");
    added += laidOut(json, depth);

    QByteArray text = m_text;
    if (container.members.isEmpty()) {
        if (!m_newline.isEmpty())
            added += m_newline + m_indent.repeated(depth - 1);
        text.replace(container.begin + 1, container.end - container.begin - 2, added);
    } else {
        text.insert(container.members.last().value.end, ',' + added);
    }
    setText(text);
}

void JsonText::replace(const JsonNode &node, const QByteArray &json)
{
    QByteArray text = m_text;
    text.replace(node.begin, node.end - node.begin, laidOut(json, depthOf(node)));
    setText(text);
}

void JsonText::remove(const JsonNode &container, qsizetype index)
{
    const QList<JsonNode::Member> &members = container.members;
    qsizetype begin = container.begin + 1;
    qsizetype end = container.end - 1;
    if (index > 0) { // from the end of the one before it, so with the comma that joins them
        begin = members[index - 1].value.end;
        end = members[index].value.end;
    } else if (members.size() > 1) {
        begin = members[index].begin;
        end = members[index + 1].begin;
    }
    QByteArray text = m_text;
    text.remove(begin, end - begin);
    setText(text);
}

} // namespace highraven
