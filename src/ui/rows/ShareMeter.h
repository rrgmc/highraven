#pragma once

#include "ui/rows/RowDrawing.h"

namespace highraven::sharemeter
{

// A percentage of something that can get full, as a bar and a number: of the accounts' plans, and
// of the computers.

// In percent. The number is bold from the first on, so that the color says nothing alone.
inline constexpr int kNearlyFull = 80;
inline constexpr int kFull = 95;

inline constexpr int kLeastWidth = 48; // of a bar with room
inline constexpr int kMostWidth = 240;

// Blue, then amber, then red.
QColor colorOf(int share);

RowPart *placeBar(RowLine &line, int share, int width);
// In a column as wide as "100%", so that the numbers line up from row to row.
RowPart *placeNumber(RowLine &line, int share, const RowStyle &style);
int numberWidth(const RowStyle &style);

} // namespace highraven::sharemeter
