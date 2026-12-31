// Render records shared by the two ways of drawing set 180.
#pragma once

#include "cell.h"
#include "suspension_math.h"

#include <vector>

class LightConvertClass;

namespace Suspension3D {

	using SuspensionMath::EndKind;
	using SuspensionMath::PostKind;
	using SuspensionMath::SpanKind;

	struct AnchorRecord {
		Cell At;
		bool IsEastWest = true;
		bool IsBank = false;
		bool IsWet = false;
		bool IsFirst = false;
		bool IsLast = false;
		PostKind Kind = PostKind::PLAIN;
		EndKind End = EndKind::NONE;
		Cell OwnerDeck;			// Adjacent deck cell that drives drawing this anchor's parts.
		int BankHeight = 0;		// Ground height at deck level (valley level).
	};

	struct DeckRecord {
		Cell At;
		int CrossingIndex = -1;
		int CellIndex = 0;		// k within its span (0..Cells-1).
		int GlobalU = 0;		// u coordinate along the whole crossing (0..TotalCells-1).
		bool IsEastWest = true;
		SpanKind Kind = SpanKind::PLAIN;
		int SpanLength = 0;
		int ValleyHeight = 0;
		int LeftHeight = 0;
		int RightHeight = 0;
		int LeftSlope = 0;
		int RightSlope = 0;
		bool HasHanger = false;
		int DrawAnchorIdx[2] = { -1, -1 };	// Anchors owned and drawn by this deck cell.
		int DrawAnchorCount = 0;
	};

	void Clear(void);
	void Register(std::vector<AnchorRecord> const & anchors, int cells);
	void Update(void);
	bool Ready(void);
	bool Is_Deck(Cell const & at);
	bool Covers(CellClass const & cell);
	void Draw(CellClass const & cell, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer,
		int brightness, DeckRecord const & deck, std::vector<AnchorRecord> const & anchors, Cell const & first, int total);
}
