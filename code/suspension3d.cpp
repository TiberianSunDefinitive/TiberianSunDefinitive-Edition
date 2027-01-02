// The hanging road, its supports and each cable link use the same crossing records as the pictures.
#include "always.h"

#include "suspension3d.h"

#include "_map.h"
#include "_theater.h"
#include "building3d.h"
#include "damagefx.h"
#include "frameprof.h"
#include "globals.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "halfcliff.h"
#include "inline.h"
#include "lightcon.h"
#include "map.h"
#include "meshclip.h"
#include "meshformat.h"
#include "observerzoom.h"
#include "scenario.h"
#include "suspension.h"
#include "tactical.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <unordered_set>

namespace {

	using namespace SuspensionMath;
	using GpuMeshPose::Mat34;
	using GpuMeshPose::Multiply;
	using Suspension3D::DeckRecord;
	using Suspension3D::AnchorRecord;

	enum Piece {
		DECK, DECK_B, CRACK, HOLE, STUB, WRECK, WRECK_B, HEAD, PIER, WATER, BANK, TOWER, STAY, BENT, LINK, DROP, TORN, LAMP, SUNK0, SUNK1, SUNK2, COUNT
	};

	char const * const _Pieces[COUNT] = {
		"DECK", "DECKB", "CRACK", "HOLE", "STUB", "WRECK", "WRECKB", "HEAD", "PIER", "WATER",
		"BANK", "TOWER", "STAY", "BENT", "LINK", "DROP", "TORN", "LAMP", "SUNK0", "SUNK1", "SUNK2"
	};

	float const CELL = 33.9411255f;
	float const ROW = 1.0f / 0.8660254f;
	float const ROAD = DECK_ROWS * ROW;
	char const * _ActiveEnding = "";
	bool _HasActive = false;
	bool _Ready = false;
	int _Room = 0;
	std::unordered_set<int> _Covered;	// Only real anchors of registered crossings. Ground workers only read this.
	std::unordered_set<int> _Drawn;
	unsigned _Picture = 0;


	int Key(Cell const & at)
	{
		return(at.Y * MAP_CELL_W + at.X);
	}


	void Name(GpuMeshInstance & inst, Piece piece, char const * ending)
	{
		std::snprintf(inst.Name, sizeof(inst.Name), "BR3D_SUSP_%s%s", _Pieces[piece], ending);
		std::snprintf(inst.Path, sizeof(inst.Path), "SUSP_%s%s.TSM", _Pieces[piece], ending);
	}


	void Name(GpuMeshInstance & inst, Piece piece)
	{
		Name(inst, piece, _ActiveEnding);
	}


	bool Set_Loaded(char const * ending)
	{
		bool loaded = true;
		GpuMeshInstance inst;
		for (int piece = 0; piece < COUNT; ++piece) {
			Name(inst, Piece(piece), ending);
			loaded = GpuMesh_Has_Bridge(inst.Name, inst.Path) && loaded;
		}
		return(loaded);
	}


	// All points count from the middle of the road, at valley level. A turn along Y interchanges the near and far sides.
	struct Slice {
		GpuMeshInstance Base;
		int Turns;
		unsigned Tufts;

		Slice(Point2D const & xpoint, int height, bool ew, Cell const & at, Rect const & clip, LightConvertClass const & drawer, int brightness)
			: Turns(ew ? 0 : 3)
		{
			// The narrow strip at the curb is continuous. Only the small clumps vary along it.
			static constexpr unsigned growth[] = {
				0x02, 0x00, 0x40, 0x18, 0x01, 0x80, 0x00, 0x24, 0x10, 0x00, 0x08, 0x20, 0x04, 0x42, 0x80, 0x00, 0x11, 0x04, 0x40
			};
			Tufts = growth[unsigned(at.X + at.Y) % std::size(growth)];
			Base.DrawX = float(xpoint.X + ISO_TILE_PIXEL_W / 2 + (ew ? 1 : -1) * ISO_TILE_PIXEL_W / 4);
			Base.DrawY = float(xpoint.Y + ISO_TILE_PIXEL_H / 4 - height * LEVEL_PIXEL_H_1);
			Set_Mesh_Clip(Base, clip);
			Base.ZAdjust = -2 - LEVEL_PIXEL_H_1 * height;
			Base.SteppedDepthKey = 0x8000 - Base.DrawY + Base.ZAdjust;
			Base.IsBuilding = Base.Bridge = Base.Upright = true;
			Base.UprightTo = ROAD;
			Base.FixtureScale = Building3D::Bridge_Lamps();
			Base.NightWindow = Base.FixtureScale;
			bool const ion = drawer.UseIonLighting;
			int const tint[] = {
				ion ? drawer.IonRedTint : drawer.NormalRedTint,
				ion ? drawer.IonGreenTint : drawer.NormalGreenTint,
				ion ? drawer.IonBlueTint : drawer.NormalBlueTint
			};
			for (int i = 0; i < 3; ++i) {
				Base.Light[i] = std::clamp(float(brightness) / 1000.0f, 0.0f, 2.0f) * float(tint[i]) / 1000.0f;
			}
			float stretch, snow;
			GpuSprite_Get_Painted_Shadow(Base.ShadowDark, stretch, snow);
		}

		void Add(Piece piece, Mat34 const & pose = Mat34::Identity(), bool reverse = false, float gone = 0.0f,
			DeckRecord const * hanger = nullptr) const
		{
			GpuMeshInstance inst = Base;
			Name(inst, piece);
			inst.Paved = piece <= STUB || piece == HEAD;
			inst.Gone = gone;
			inst.CastShadow = gone <= 0.0f && piece != DROP && piece != TORN;
			if (piece == WRECK || piece == WRECK_B || piece == WATER || piece >= SUNK0) {
				inst.Floor[2] = 1.0f;
			}
			Mat34 const turn = Mat34::Quarters_Z(Turns + (reverse ? 2 : 0));
			Mat34 nodes[GpuMeshPose::RIG_NODES_MAX];
			float lights[GpuMeshFormat::LIGHTS_MAX] = {};
			int parents[GpuMeshPose::RIG_NODES_MAX];
			float pivots[GpuMeshPose::RIG_NODES_MAX][3];
			char const * names[GpuMeshPose::RIG_NODES_MAX];
			if (!GpuMesh_Node_List(inst.Name, inst.PartCount, parents, pivots, names)) {
				return;
			}
			if (hanger != nullptr) {
				for (int side = 0; side < 2; ++side) {
					bool const near_side = (side == 0) == (hanger->IsEastWest != reverse);
					lights[side] = piece == TORN || !Map[hanger->At].IsBridgeDeck ? 0.0f : 0.5f * float(Lamp_State(hanger->CellIndex, near_side));
				}
				inst.Lights = lights;
			}
			for (int i = 0; i < inst.PartCount; ++i) {
				Mat34 part = pose;
				if (piece <= HOLE && std::strncmp(names[i], "bud", 3) == 0 && names[i][3] >= '0' && names[i][3] <= '7'
					&& (Tufts & (1u << (names[i][3] - '0'))) == 0) {
					inst.PartsLeftOut |= 1u << i;
				}
				if (hanger != nullptr) {
					// A hanging rod is 100 rows long at rest. Only its shaft changes length, never the socket or foot.
					float const height = float(hanger->RightHeight);
					if (std::strncmp(names[i], "wire", 4) == 0) {
						float const scale = std::max(1.0f, 1.10f / (0.76f * std::max(Camera_Buffer_Zoom(), 1.0f)));
						float const y = float(LINE_NEAR_T - 1.0) * CELL * (names[i][4] == 'L' ? -1.0f : 1.0f);
						part.M[0] = part.M[5] = scale;
						part.M[7] = y * (1.0f - scale);
						part.M[10] = height / 100.0f;
					} else if (std::strncmp(names[i], "lens", 4) == 0) {
						if (inst.FixtureScale <= 0.0f || lights[names[i][4] == 'L' ? 0 : 1] <= 0.0f) {
							inst.PartsLeftOut |= 1u << i;
						}
					} else if (std::strcmp(names[i], "shoe") == 0) {
						part.M[11] = ROAD + 100.0f * ROW;
					} else if (std::strcmp(names[i], "moss") == 0 && hanger->CellIndex % 3 != 0) {
						inst.PartsLeftOut |= 1u << i;
					}
				}
				nodes[i] = Multiply(turn, part);
			}
			inst.Parts = nodes;
			GpuMesh_Add_Instance(inst);
		}

		void Cable(int from, int height, int climb) const
		{
			// Stretch along the shaft before turning, leaving the round section unchanged.
			float const dz = float(climb) * ROW;
			Mat34 link = Mat34::RotY(-std::atan2(dz, CELL));
			link.M[0] = 1.0f;
			link.M[8] = dz / CELL;
			link.M[3] = float(from) * CELL;
			link.M[11] = ROAD + float(height) * ROW;
			Add(LINK, link);
		}
	};


	void Draw_Fallen(Slice slice, CellClass const & cell, DeckRecord const & dr, float clearing)
	{
		float age = 1.0e6f;
		if (!cell.IsBridgeDeck) {
			NarrowHigh::SpanStruct span;
			int index;
			if (!NarrowHigh::Fallen_At(cell, span, index)) {
				return;
			}
			age = NarrowHigh::Fall_Age(span, index);
		}
		int const k = dr.CellIndex;
		if (age < float(NarrowHigh::FALL_FRAMES)) {
			float const fraction = std::max(0.0f, age) / float(NarrowHigh::FALL_FRAMES);
			float const drop = ROAD * fraction * fraction;
			// The four waiting twists, in the same order as Frame_Tilt. Ease into the falling slab.
			float const twist[] = { -7.0f, 7.0f, -14.0f, 14.0f };
			float const roll = twist[k & 3] * (dr.IsEastWest ? -0.017453293f : 0.017453293f) * (1.0f - fraction);
			Mat34 const lean = Multiply(Mat34::RotX(roll), Mat34::Translation(0, 0, -ROAD));
			slice.Base.Floor[2] = 1.0f;
			slice.Add(age < 0.0f ? CRACK : HOLE, Multiply(Mat34::Translation(0, 0, ROAD - drop), lean));
		} else {
			bool const water = NarrowHigh::Sinks_At(cell);
			if (water) {
				// As in Frame_Sunk, a corner of a tilted slab remains above the water until repair.
				float const elapsed = age - float(NarrowHigh::FALL_FRAMES);
				float const settled = std::min(elapsed / float(NarrowHigh::SINK_FRAMES), 1.0f);
				float const lift = (1.0f - settled) * 3.0f - clearing * 12.0f;
				float const keep = (settled < 1.0f ? 0.65f + 0.35f * settled : 0.72f) * (1.0f - clearing);
				slice.Add(Piece(SUNK0 + k % 3), Mat34::Translation(0, 0, lift * ROW), false, 1.0f - keep);
			} else {
				slice.Add((k & 1) ? WRECK_B : WRECK, Mat34::Translation(0, 0, -7.0f * clearing * ROW), (k & 2) != 0, clearing);
			}
		}
		if (clearing <= 0.0f && age >= 0.0f && (k == 0 || k == dr.SpanLength - 1)) {
			slice.Add(STUB, Mat34::Identity(), k != 0);
		}
	}
}


void Suspension3D::Clear(void)
{
	_Covered.clear();
	_Room = 0;
	_Ready = false;
	_ActiveEnding = "";
	_HasActive = false;
	_Drawn.clear();
}


void Suspension3D::Register(std::vector<AnchorRecord> const & anchors, int cells)
{
	_Room += 5 * cells + 5 * int(anchors.size());
	for (AnchorRecord const & ar : anchors) {
		CellClass const & cell = Map[ar.At];
		int const piece = int(cell.ITType) - HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SUSPENSION_BRIDGES].FirstTile;
		int const wide = ar.IsEastWest ? (piece == TILE_END_WEST ? 3 : 2) : 4;
		int const slots = (piece == TILE_END_WEST || piece == TILE_END_NORTH) ? 12 : 8;
		for (int sub = 0; sub < slots; ++sub) {
			Cell const at(ar.At.X + sub % wide - cell.SubTile % wide, ar.At.Y + sub / wide - cell.SubTile / wide);
			if (Map.Is_Valid(at) && Map[at].ITType == cell.ITType && Map[at].SubTile == sub) {
				_Covered.insert(Key(at));
			}
		}
		if (ar.End == EndKind::STAY) {
			int const delta = ar.IsFirst ? -3 : 3;
			for (int dt : { -2, 1 }) {
				Cell const at = ar.At + (ar.IsEastWest ? Cell(delta, dt) : Cell(dt, delta));
				int const block = (ar.IsEastWest ? TILE_BLOCKS_WEST : TILE_BLOCKS_NORTH) + (ar.IsFirst ? 0 : 1);
				if (Map.Is_Valid(at) && int(Map[at].ITType) == HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SUSPENSION_BRIDGES].FirstTile + block) {
					_Covered.insert(Key(at));
				}
			}
		}
	}
}


void Suspension3D::Update(void)
{
	_Ready = false;
	if (_Room == 0 || Scen == nullptr || !GpuSprite_Skip_Cpu || GpuSprite_Ghost_Open() || !Building3D::Enabled() || !GpuMesh_Has_Room()) {
		return;
	}
	char const * const target = Building3D::Bridge_Ending("SUSPBR01");
	if (std::strcmp(target, "_PNW") != 0 && std::strcmp(target, "_TKY") != 0) {
		return;
	}
	bool const room = GpuMesh_Remaining_Room() >= std::max(256, _Room);
	if (Set_Loaded(target)) {
		_ActiveEnding = target;
		_HasActive = true;
		_Ready = room;
	} else if (_HasActive && std::strcmp(_ActiveEnding, target) != 0 && Set_Loaded(_ActiveEnding)) {
		_Ready = room;
		FrameProf::Add(FrameProf::S_V_Mesh_Standin_Stage, 1.0);
	}
}


bool Suspension3D::Ready(void)
{
	return(_Ready && GpuSprite_Skip_Cpu);
}


bool Suspension3D::Is_Deck(Cell const & at)
{
	return(Ready() && Suspension::Is_Hung_Deck(at));
}


bool Suspension3D::Covers(CellClass const & cell)
{
	if (!_Ready) {
		return(false);
	}
	int const piece = int(cell.ITType) - HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SUSPENSION_BRIDGES].FirstTile;
	// The two raised diamonds carry the valley floor beneath a land pier.
	if ((piece == TILE_PIER_EW && (cell.SubTile == 2 || cell.SubTile == 4))
		|| (piece == TILE_PIER_NS && (cell.SubTile == 1 || cell.SubTile == 2))) {
		return(false);
	}
	return(piece >= 0 && piece < TILE_COUNT && _Covered.count(Key(cell.CellID)) != 0);
}


void Suspension3D::Draw(CellClass const & cell, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer,
	int brightness, DeckRecord const & dr, std::vector<AnchorRecord> const & anchors, Cell const & first, int total)
{
	if (_Picture != GpuMesh_Picture()) {
		_Picture = GpuMesh_Picture();
		_Drawn.clear();
	}
	if (!_Drawn.insert(Key(dr.At)).second) {
		return;
	}
	WeatheringState const wx = Gpu_Weathering_For_Overlay(true, 0, 0, true);		// No snow, as on every other span.
	WeatheringScope const weather(wx, wx.active);
	bool const ew = dr.IsEastWest;
	Slice const slice(xpoint, dr.ValleyHeight, ew, dr.At, cliprect, drawer, brightness);
	for (int i = 0; i < dr.DrawAnchorCount; ++i) {
		AnchorRecord const & ar = anchors[dr.DrawAnchorIdx[i]];
		if (Map.Is_Shrouded_Apparent(Coord_Whole(ar.At))) {
			continue;
		}
		int const du = ew ? ar.At.X - dr.At.X : ar.At.Y - dr.At.Y;
		Point2D const shift(du * (ew ? 24 : -24), du * 12);
		Slice const support(xpoint + shift, ar.BankHeight, ew, ar.At, cliprect, drawer, brightness);
		support.Add(ar.IsBank ? HEAD : ar.IsWet ? WATER : PIER, Mat34::Identity(), ar.IsLast);
		support.Add(DECK);
		if (ar.Kind == PostKind::TOWER) {
			support.Add(ar.IsBank ? BANK : TOWER);
		}
		if (ar.End != EndKind::NONE) {
			support.Add(ar.End == EndKind::STAY ? STAY : BENT, Mat34::Identity(), ar.IsLast);
		}
	}

	if (Map.Is_Shrouded_Apparent(Coord_Whole(dr.At))) {
		return;
	}
	float const clearing = DamageFX::Wreck_Clearing(dr.At);
	bool const standing = cell.IsBridgeDeck && clearing != 0.0f;
	int const damage = int(cell.OverlayData) - (ew ? OVERLAYDATA_BRIDGE_EW_FULL1 : OVERLAYDATA_BRIDGE_NS_FULL1);
	bool const broken = cell.IsBridgeDeck && damage == OVERLAYDATA_BRIDGE_EW_DAMAGED;
	if (!cell.IsBridgeDeck || clearing >= 0.0f) {
		Draw_Fallen(slice, cell, dr, std::max(0.0f, clearing));
	}
	if (standing) {
		int const form = (dr.At.X ^ dr.At.Y) & 1;
		if (broken) {
			slice.Add(HOLE);
		} else if (damage == OVERLAYDATA_BRIDGE_EW_TRANSITION1 || damage == OVERLAYDATA_BRIDGE_EW_TRANSITION2) {
			slice.Add(CRACK, Mat34::Identity(), damage == OVERLAYDATA_BRIDGE_EW_TRANSITION1);
		} else {
			slice.Add(form ? DECK_B : DECK);
		}
	}
	if (dr.Kind != SpanKind::PLAIN) {
		slice.Cable(-1, dr.LeftHeight, dr.LeftSlope);
		if (dr.CellIndex == dr.SpanLength - 1) {
			slice.Cable(0, dr.RightHeight, dr.RightSlope);
		}
	}
	if (dr.HasHanger) {
		bool const torn = (!standing && dr.Kind == SpanKind::MAIN) || broken;
		slice.Add(torn ? TORN : DROP, Mat34::Translation(0, 0, ROAD + dr.RightHeight * ROW), torn && (dr.CellIndex & 1), 0, &dr);
	}
	if (standing) {
		for (bool near_side : { false, true }) {
			if (!Is_Lamp_Post_Slot(dr.GlobalU, total, near_side)) {
				continue;
			}
			bool const clear = std::all_of(anchors.begin(), anchors.end(), [&](AnchorRecord const & ar) {
				return(Lamp_Post_Clear_Of_Anchor(dr.GlobalU, ew ? ar.At.X - first.X : ar.At.Y - first.Y));
			});
			if (clear) {
				bool const reverse = ew != near_side;
				slice.Add(LAMP, Mat34::Translation(reverse ? float(-2 * LAMP_HEAD_DU) * CELL : 0.0f, 0, 0), reverse);
			}
		}
	}
}
