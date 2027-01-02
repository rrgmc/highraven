#include "ui/rows/CountsBoard.h"

#include "mirante/look/Colors.h"
#include "mirante/look/PlainText.h"
#include "ui/data/SessionCounts.h"
#include "ui/data/Texts.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/style/IconLibrary.h"

#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>

#include <algorithm>
#include <limits>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

using Shape = CountsBoard::Placed::Shape;

constexpr int kMargin = 10;
constexpr int kGap = 6;     // between two boxes
constexpr int kApart = 12;  // between two groups
constexpr int kIndent = 14; // of a heading in another
constexpr int kBoxPadding = 9;
constexpr int kLinePadding = 7;
constexpr int kCardPadding = 9;
constexpr int kDot = 8;
constexpr int kIconGap = 4; // between an icon and its name
constexpr qreal kRound = 6;

// The large number of a box.
QFont numberFont(const RowStyle &style)
{
    QFont font = style.font(Look::Strong);
    if (font.pointSizeF() > 0)
        font.setPointSizeF(font.pointSizeF() * 1.5);
    else
        font.setPixelSize(font.pixelSize() * 3 / 2);
    return font;
}

int boxHeight(const RowStyle &style)
{
    return QFontMetrics(numberFont(style)).height() + style.smallLineHeight() + kBoxPadding;
}

int lineBoxHeight(const RowStyle &style)
{
    return style.smallLineHeight() + 2;
}

// As high as the small text, in every line.
int iconSide(const RowStyle &style)
{
    return style.metrics(Look::Small).height();
}

// What an icon takes before a name.
int iconRoom(bool hasIcon, const RowStyle &style)
{
    return hasIcon ? iconSide(style) + kIconGap : 0;
}

int nameWidth(const SessionRow &group, bool hasIcon, const RowStyle &style)
{
    return kDot + kGap + iconRoom(hasIcon, style) + style.width(group.label, Look::Strong) +
           RowLine::kGap +
           style.width(QString::number(group.count), Look::Dim);
}

// The width in which about 8 letters of a name show, as of "Ready to archive". With less, names are
// hard to tell apart. The font's own average letter is wider than those of most names.
int readableWidth(const RowStyle &style)
{
    return style.width(u"Ready to\u2026"_s, Look::Small);
}

// The width that a box needs for its number and its name, of which it shows `mostName` at most. A
// long name is cut.
int neededWidth(const SessionRow &group, bool hasIcon, Shape shape, const RowStyle &style,
                int mostName = std::numeric_limits<int>::max())
{
    const int label =
        iconRoom(hasIcon, style) + std::min(mostName, style.width(group.label, Look::Small));
    const int most = 11 * style.lineHeight();
    const QString number = QString::number(group.count);
    if (shape == Shape::Line)
        return std::min(most, style.width(number, Look::SmallStrong) + kGap + label +
                                  2 * kLinePadding);
    const int wide =
        std::max(QFontMetrics(numberFont(style)).horizontalAdvance(number) + 1, label);
    return std::clamp(wide + 2 * kBoxPadding, 3 * style.lineHeight(), most);
}

// Shares a width out among `count` things that need `least` each: how many go in each line. Every
// line is as wide as the panel, and has about as many as the others. What does not fill the width
// would be decided here.
std::vector<int> linesFor(int count, int least, int width, int gap)
{
    const int most = std::clamp((width + gap) / (least + gap), 1, std::max(1, count));
    const int lines = (count + most - 1) / most;
    std::vector<int> each;
    for (int line = 0; line < lines; ++line)
        each.push_back(count / lines + (line < count % lines ? 1 : 0));
    return each;
}

// The place of one of the things in such a line. The last one ends where the line does.
QRect placeIn(int at, int count, const QRect &line, int gap)
{
    const int room = line.width() - gap * (count - 1);
    const int left = room * at / count + gap * at;
    const int right = room * (at + 1) / count + gap * at;
    return {line.left() + left, line.top(), right - left, line.height()};
}

class Arranger
{
public:
    // Without `looks`, no group has an icon.
    Arranger(const CountedGroups &groups, CountsView view, const PillLooks *looks,
             const RowStyle &style, int width)
        : m_groups(groups),
          m_view(view),
          m_looks(looks),
          m_style(style),
          m_rows(groups.rows),
          m_boxes(std::max(0, int(groups.group.size()) - 1)),
          m_width(width - 2 * kMargin)
    {
    }

    CountsBoard::Arranged arrange()
    {
        if (m_rows.empty())
            return {};
        int bottom = 0;
        if (m_boxes == 0) { // one level: nothing to put a name over
            const Shape shape = m_view == CountsView::Lines ? Shape::Line : Shape::Box;
            bottom = addBoxes(0, m_rows.size(), {kMargin, kMargin, m_width, 0}, shape, {});
        } else {
            measure();
            bottom = addLevel(0, m_rows.size(), kMargin, {});
        }
        m_arranged.size = {m_width + 2 * kMargin, bottom + kMargin};
        return std::move(m_arranged);
    }

private:
    size_t endOf(size_t row, size_t end) const
    {
        const int depth = m_rows[row].depth;
        for (++row; row < end && m_rows[row].depth > depth; ++row) {
        }
        return row;
    }

    // What the columns of the names and of the table go by: all groups, so that they line up.
    void measure()
    {
        for (const SessionRow &row : m_rows) {
            if (row.depth == m_boxes - 1)
                m_names = std::max(m_names, nameWidth(row, iconOf(row).has_value(), m_style));
        }
        m_names = std::min(m_names, m_width * 2 / 5);
        if (m_view == CountsView::Table) {
            const int least = 3 * m_style.lineHeight();
            const int columns = int(m_groups.columns.size());
            // More than fit are scrolled to.
            m_width = std::max(m_width, m_names + kApart + columns * (least + kGap) - kGap);
        }
    }

    std::optional<PillFace> iconOf(const SessionRow &group) const
    {
        return m_looks ? iconOfGroup(group, *m_looks) : std::nullopt;
    }

    void add(Shape shape, const SessionRow &group, const QStringList &around, const QRect &rect)
    {
        m_arranged.items.push_back({shape, group, around, rect, iconOf(group)});
    }

    // Boxes as wide as each other, in one line for as long as the names can be read there, if need
    // be cut. Otherwise in several, with whole names. Gives where they end.
    int addBoxes(size_t begin, size_t end, QRect line, Shape shape, const QStringList &around)
    {
        const int count = int(end - begin);
        int least = 1;
        int leastCut = 1;
        for (size_t row = begin; row < end; ++row) {
            const bool hasIcon = iconOf(m_rows[row]).has_value();
            least = std::max(least, neededWidth(m_rows[row], hasIcon, shape, m_style));
            leastCut = std::max(leastCut, neededWidth(m_rows[row], hasIcon, shape, m_style,
                                                      readableWidth(m_style)));
        }
        const bool fitsCut = count * (leastCut + kGap) - kGap <= line.width();
        line.setHeight(shape == Shape::Line ? lineBoxHeight(m_style) : boxHeight(m_style));
        size_t row = begin;
        for (const int inLine :
             fitsCut ? std::vector{count} : linesFor(count, least, line.width(), kGap)) {
            for (int at = 0; at < inLine; ++at)
                add(shape, m_rows[row++], around, placeIn(at, inLine, line, kGap));
            line.translate(0, line.height() + kGap);
        }
        return line.top() - kGap;
    }

    int addLevel(size_t begin, size_t end, int top, const QStringList &around)
    {
        if (m_rows[begin].depth == m_boxes - 1)
            return addNamed(begin, end, top, around);
        for (size_t row = begin; row < end;) {
            const size_t next = endOf(row, end);
            const int left = kMargin + m_rows[row].depth * kIndent;
            const QRect heading(left, top, m_width + kMargin - left, m_style.lineHeight() + 4);
            add(Shape::Heading, m_rows[row], around, heading);
            top = addLevel(row + 1, next, heading.bottom() + 1 + kGap + 2,
                           around + QStringList{m_rows[row].fullLabel()});
            row = next;
            if (row < end)
                top += kApart;
        }
        return top;
    }

    // The groups whose own groups are the boxes.
    int addNamed(size_t begin, size_t end, int top, const QStringList &around)
    {
        std::vector<std::pair<size_t, size_t>> groups; // with the ends of their boxes
        for (size_t row = begin; row < end; row = groups.back().second)
            groups.emplace_back(row, endOf(row, end));
        switch (m_view) {
        case CountsView::Lines:
            return addLines(groups, top, around);
        case CountsView::Cards:
            return addCards(groups, top, around);
        case CountsView::Table:
            return addTable(groups, top, around);
        case CountsView::Boxes:
            break;
        }
        for (const auto &[row, last] : groups) {
            if (row != begin)
                top += kApart;
            top = addNameAndBoxes(row, last, {kMargin, top, m_width, 0}, around);
        }
        return top;
    }

    using Groups = std::vector<std::pair<size_t, size_t>>;

    int addNameAndBoxes(size_t row, size_t last, QRect room, const QStringList &around)
    {
        room.setHeight(m_style.lineHeight());
        add(Shape::Name, m_rows[row], around, room);
        room.translate(0, room.height() + 3);
        return addBoxes(row + 1, last, room, Shape::Box,
                        around + QStringList{m_rows[row].fullLabel()});
    }

    int addLines(const Groups &groups, int top, const QStringList &around)
    {
        // Where the boxes would have no room beside them, the names go over them.
        const bool isBeside = m_width >= 18 * m_style.lineHeight();
        const int height = std::max(m_style.lineHeight(), lineBoxHeight(m_style));
        for (const auto &[row, last] : groups) {
            if (row != groups.front().first) {
                m_arranged.lines.emplace_back(kMargin, top + kGap, m_width, 1);
                top += 2 * kGap + 1;
            }
            const QStringList inside = around + QStringList{m_rows[row].fullLabel()};
            add(Shape::Name, m_rows[row], around,
                {kMargin, top, isBeside ? m_names : m_width, height});
            const int left = isBeside ? m_names + kApart : 0;
            const int from =
                isBeside ? top + (height - lineBoxHeight(m_style)) / 2 : top + height + 2;
            const int bottom = addBoxes(row + 1, last, {kMargin + left, from, m_width - left, 0},
                                        Shape::Line, inside);
            top = isBeside ? std::max(bottom, top + height) : bottom;
        }
        return top;
    }

    int addCards(const Groups &groups, int top, const QStringList &around)
    {
        const int least = 9 * m_style.lineHeight();
        size_t group = 0;
        for (const int count : linesFor(int(groups.size()), least, m_width, kApart)) {
            const size_t firstCard = m_arranged.cards.size();
            int bottom = top;
            for (int at = 0; at < count; ++at, ++group) {
                const QRect card = placeIn(at, count, {kMargin, top, m_width, 0}, kApart);
                m_arranged.cards.push_back(card);
                const auto &[row, last] = groups[group];
                bottom = std::max(
                    bottom,
                    addNameAndBoxes(row, last, card.adjusted(kCardPadding, kGap, -kCardPadding, 0),
                                    around) +
                        kCardPadding);
            }
            // As high as the highest one beside it.
            for (size_t card = firstCard; card < m_arranged.cards.size(); ++card)
                m_arranged.cards[card].setHeight(bottom - top);
            top = bottom + kApart;
        }
        return top - kApart;
    }

    int addTable(const Groups &groups, int top, const QStringList &around)
    {
        const std::vector<SessionRow> &columns = m_groups.columns;
        const int count = int(columns.size());
        const int left = m_names + kApart;
        QRect line(kMargin + left, top, m_width - left, m_style.smallLineHeight());
        for (int at = 0; at < count; ++at)
            add(Shape::Column, columns[size_t(at)], {}, placeIn(at, count, line, kGap));
        line.moveTop(line.bottom() + 1 + kGap / 2);
        line.setHeight(m_style.lineHeight() + 2);
        for (const auto &[row, last] : groups) {
            add(Shape::Name, m_rows[row], around, {kMargin, line.top(), m_names, line.height()});
            const QStringList inside = around + QStringList{m_rows[row].fullLabel()};
            for (int at = 0; at < count; ++at) {
                const QRect place = placeIn(at, count, line, kGap);
                const auto from = m_rows.begin() + std::ptrdiff_t(row) + 1;
                const auto to = m_rows.begin() + std::ptrdiff_t(last);
                const auto found = std::find_if(from, to, [&](const SessionRow &one) {
                    return one.value == columns[size_t(at)].value;
                });
                if (found == to)
                    m_arranged.blanks.push_back(place.center());
                else
                    add(Shape::Cell, *found, inside, place);
            }
            line.translate(0, line.height() + kGap / 2);
        }
        return line.top() - kGap / 2;
    }

    const CountedGroups &m_groups;
    const CountsView m_view;
    const PillLooks *const m_looks;
    const RowStyle &m_style;
    const std::vector<SessionRow> &m_rows;
    const int m_boxes; // the depth of the innermost groups
    int m_width;       // between the margins
    int m_names = 0;   // the width of the names that boxes are beside
    CountsBoard::Arranged m_arranged;
};

} // namespace

// A name or a box. A widget of its own, so that it has a tooltip and a name for a screen reader.
class CountItem : public QWidget
{
public:
    CountItem(CountsBoard &board, QWidget *parent) : QWidget(parent), m_board(board) {}

    void show(const CountsBoard::Placed &placed, const QColor &color)
    {
        m_shape = placed.shape;
        m_group = placed.group;
        m_icon = placed.icon;
        m_color = color;
        const QStringList names = placed.around + QStringList{m_group.fullLabel()};
        const QString said = u"%1: %2"_s.arg(names.join(u", "_s), texts::sessions(m_group.count));
        setAccessibleName(said);
        QStringList lines{said};
        if (m_group.needsInput > 0)
            lines << texts::needInput(m_group.needsInput);
        if (m_group.stuck > 0)
            lines << texts::possiblyStuck(m_group.stuck);
        if (m_board.isClickable())
            lines << CountsBoard::tr("Click to flash them in the session lists.");
        setToolTip(mirante::plainToolTip(lines.join(u'\n')));
        if (m_board.isClickable())
            setCursor(Qt::PointingHandCursor);
        else
            unsetCursor();
        setGeometry(placed.rect);
        setVisible(true);
        update();
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const RowStyle &style = m_board.rowStyle();
        const QString number = QString::number(m_group.count);
        switch (m_shape) {
        case Shape::Heading:
            painter.setPen(Qt::NoPen);
            painter.setBrush(mirante::colors::mix(
                style.palette().color(QPalette::Base), style.palette().color(QPalette::Text),
                rowcolors::headingShade(mirante::colors::isDark(style.palette()))));
            painter.drawRoundedRect(rect(), 4, 4);
            paintName(painter, rect().adjusted(7, 0, -7, 0));
            return;
        case Shape::Name:
            paintName(painter, rect());
            return;
        case Shape::Column:
            paintLabel(painter, rect(), Look::SmallDim, {}, Qt::AlignHCenter, {});
            return;
        case Shape::Box:
        case Shape::Line:
        case Shape::Cell:
            break;
        }

        const QColor color = m_color.isValid() ? m_color : rowcolors::neutral;
        const QColor ink = style.inked(color);
        painter.setPen(Qt::NoPen);
        painter.setBrush(style.fill(color));
        painter.drawRoundedRect(rect(), kRound, kRound);
        if (m_shape == Shape::Cell) {
            paintText(painter, rect(), number, Look::Strong, ink, Qt::AlignCenter);
        } else if (m_shape == Shape::Line) {
            const int width = style.width(number, Look::SmallStrong);
            QRect room = rect().adjusted(kLinePadding, 0, -kLinePadding, 0);
            if (m_board.isCentered()) {
                const int both = width + kGap + iconRoom(m_icon.has_value(), style) +
                                 style.width(m_group.label, Look::Small);
                room.setLeft(room.left() + std::max(0, (room.width() - both) / 2));
            }
            paintText(painter, room, number, Look::SmallStrong, ink, Qt::AlignLeft);
            room.setLeft(room.left() + width + kGap);
            paintLabel(painter, room, Look::Small, ink, Qt::AlignLeft, style.fill(color));
        } else {
            const QRect room =
                rect().adjusted(kBoxPadding, kBoxPadding / 2, -kBoxPadding, -kBoxPadding / 2);
            painter.setPen(ink);
            painter.setFont(numberFont(style));
            const Qt::Alignment side = m_board.isCentered() ? Qt::AlignHCenter : Qt::AlignLeft;
            painter.drawText(room, int(side | Qt::AlignTop), number);
            QRect label = room;
            label.setTop(room.bottom() + 1 - style.smallLineHeight());
            paintLabel(painter, label, Look::Small, ink, side, style.fill(color));
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        event->setAccepted(m_board.isClickable() && event->button() == Qt::LeftButton);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (!m_board.isClickable() || event->button() != Qt::LeftButton ||
            !rect().contains(event->position().toPoint()))
            return;
        // Whoever is told can make this item another one.
        const SessionRow group = m_group;
        const QColor color = m_color;
        emit m_board.clicked(group, color);
    }

    void contextMenuEvent(QContextMenuEvent *event) override
    {
        if (m_group.path.isEmpty()) // all of the sessions
            return;
        // What the menu changes can make this item another one.
        const SessionRow group = m_group;
        emit m_board.menuWanted(group, event->globalPos());
    }

private:
    // The dot of its color, its name and its count.
    void paintName(QPainter &painter, QRect room) const
    {
        const RowStyle &style = m_board.rowStyle();
        if (m_color.isValid()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(m_color);
            painter.drawEllipse(
                QRectF(room.left(), room.center().y() + 1 - kDot / 2.0, kDot, kDot));
            room.setLeft(room.left() + kDot + kGap);
        }
        const QString number = QString::number(m_group.count);
        const int forNumber = style.width(number, Look::Dim) + RowLine::kGap;
        const int width = std::min(iconRoom(m_icon.has_value(), style) +
                                       style.width(m_group.label, Look::Strong),
                                   room.width() - forNumber);
        paintLabel(painter, {room.left(), room.top(), width, room.height()}, Look::Strong, {},
                   Qt::AlignLeft, {});
        room.setLeft(room.left() + width + RowLine::kGap);
        paintText(painter, room, number, Look::Dim, {}, Qt::AlignLeft);
    }

    // The name after its icon, if it has one. Without a `color`, both have their own. The icon is
    // to show on the `ground`, which is that of the board when it is invalid.
    void paintLabel(QPainter &painter, QRect room, Look look, const QColor &color,
                    Qt::Alignment side, const QColor &ground) const
    {
        const RowStyle &style = m_board.rowStyle();
        if (m_icon) {
            const int before = iconRoom(true, style);
            if (side & Qt::AlignHCenter) {
                const int both = before + style.width(m_group.label, look);
                room.setLeft(room.left() + std::max(0, (room.width() - both) / 2));
                side = Qt::AlignLeft;
            }
            const int size = iconSide(style);
            const QRectF place(room.left(), room.top() + (room.height() - size) / 2, size, size);
            const QColor ink = color.isValid()           ? color
                               : m_icon->color.isValid() ? m_icon->color
                                                         : style.color(Look::Dim);
            const QColor under =
                ground.isValid() ? ground : style.palette().color(QPalette::Base);
            if (!iconlibrary::paint(painter, place, m_icon->chosenIcon, ink, under))
                icons::paint(painter, place, m_icon->icon, ink);
            room.setLeft(room.left() + before);
        }
        paintText(painter, room, m_group.label, look, color, side);
    }

    void paintText(QPainter &painter, const QRect &room, const QString &text, Look look,
                   const QColor &color, Qt::Alignment side) const
    {
        const RowStyle &style = m_board.rowStyle();
        painter.setFont(style.font(look));
        painter.setPen(color.isValid() ? color : style.color(look));
        painter.drawText(room, int(side | Qt::AlignVCenter) | Qt::TextSingleLine,
                         style.metrics(look).elidedText(text, Qt::ElideRight, room.width()));
    }

    CountsBoard &m_board;
    Shape m_shape = Shape::Box;
    SessionRow m_group;
    std::optional<PillFace> m_icon;
    QColor m_color;
};

// What is under the items: the cards, the lines and the blanks of a table.
class CountsBoard::Content : public QWidget
{
public:
    explicit Content(CountsBoard &board) : m_board(board) {}

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QPalette &palette = m_board.rowStyle().palette();
        const QColor base = palette.color(QPalette::Base);
        const QColor text = palette.color(QPalette::Text);
        painter.setPen(QPen(mirante::colors::mix(base, text, 0.18), 1));
        painter.setBrush(mirante::colors::mix(base, text, 0.025));
        for (const QRect &card : m_board.m_arranged.cards)
            painter.drawRoundedRect(QRectF(card).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
        for (const QRect &line : m_board.m_arranged.lines)
            painter.fillRect(line, mirante::colors::mix(base, text, 0.09));
        painter.setPen(Qt::NoPen);
        painter.setBrush(mirante::colors::mix(base, text, 0.3));
        for (const QPoint &blank : m_board.m_arranged.blanks)
            painter.drawEllipse(QPointF(blank), 1.4, 1.4);
    }

private:
    const CountsBoard &m_board;
};

CountsBoard::CountsBoard(const CountedGroups &groups, const GroupColors &colors,
                         const PillLooks &looks, QWidget *parent)
    : QScrollArea(parent),
      m_groups(groups),
      m_colors(colors),
      m_looks(looks),
      m_content(new Content(*this))
{
    setFrameShape(QFrame::NoFrame);
    viewport()->setBackgroundRole(QPalette::Base);
    setWidget(m_content);
    m_content->setAutoFillBackground(false); // setWidget() turns it on
}

const RowStyle &CountsBoard::rowStyle() const
{
    if (!m_style || !m_style->isFor(font(), palette()))
        m_style.emplace(font(), palette());
    return *m_style;
}

void CountsBoard::setView(CountsView view)
{
    if (std::exchange(m_view, view) != view)
        showAgain();
}

void CountsBoard::setCentered(bool centered)
{
    if (std::exchange(m_isCentered, centered) != centered)
        showAgain();
}

void CountsBoard::setIcons(bool icons)
{
    if (std::exchange(m_hasIcons, icons) != icons)
        showAgain();
}

void CountsBoard::setClickable(bool clickable)
{
    if (std::exchange(m_isClickable, clickable) != clickable)
        showAgain();
}

void CountsBoard::showAgain()
{
    m_arranged = Arranger(m_groups, m_view, m_hasIcons ? &m_looks : nullptr, rowStyle(),
                          viewport()->width())
                     .arrange();
    m_content->resize(m_arranged.size);
    verticalScrollBar()->setSingleStep(rowStyle().lineHeight());
    while (m_items.size() < m_arranged.items.size())
        m_items.push_back(new CountItem(*this, m_content));
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (i < m_arranged.items.size()) {
            const Placed &placed = m_arranged.items[i];
            m_items[i]->show(placed, placed.group.path.isEmpty()
                                         ? QColor() // all of the sessions
                                         : colorOfGroup(placed.group, m_colors));
        } else {
            m_items[i]->hide();
        }
    }
    m_content->update();
}

// When the scroll bar comes, the board is narrower, and comes here again.
void CountsBoard::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);
    if (event->size().width() != event->oldSize().width())
        showAgain();
}

void CountsBoard::changeEvent(QEvent *event)
{
    QScrollArea::changeEvent(event);
    if (m_content &&
        (event->type() == QEvent::FontChange || event->type() == QEvent::PaletteChange))
        showAgain();
}

} // namespace highraven
