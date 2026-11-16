#include "WbUiSimHost.h"
#include "wb/present/why.h"

#include "wb/present/pose.h"
#include "wb/track.h"
#include <unordered_set>
#include <deque>

FWbUiSimHost::FWbUiSimHost() = default;
FWbUiSimHost::~FWbUiSimHost() = default;

bool FWbUiSimHost::Start(wb::ContentReadFn Read, void* User, const std::string& MapText, std::string& Err)
{
	const wb::ContentPtr Building = wb::load_content(Read, User, &Err);   // rail: the core's one way to load content
	if (!Building)
	{
		return false;
	}
	auto NewSim = std::make_unique<wb::Sim>(Building);
	if (!NewSim->load_map(MapText, &Err))
	{
		return false;
	}
	NewSim->step(1);
	Owned_ = std::move(NewSim);
	Sim_ = Owned_.get();
	return true;
}

void FWbUiSimHost::Step(int Ticks)
{
	if (Owned_ && Ticks > 0)   // an attached simulation is stepped by its owner
	{
		Owned_->step(Ticks);
	}
}

std::shared_ptr<const wb::Snapshot> FWbUiSimHost::Snapshot() const
{
	return Sim_ ? Sim_->snapshot() : nullptr;
}

wb::Plan FWbUiSimHost::Plan(const wb::Command& Command) const
{
	if (!Sim_)
	{
		wb::Plan None;
		wb::PlanProblem Problem;
		Problem.code = wb::Err::NoSuchEntity;
		None.problems.push_back(Problem);
		return None;
	}
	return Sim_->plan(Command);
}

void FWbUiSimHost::Submit(const wb::Command& Command)
{
	if (Sim_) { Sim_->submit(Command); }
}

const char* FWbUiSimHost::ErrText(wb::Err Code) { return wb::err_text(Code); }

wb::Command FWbUiSimHost::DragTrack(int X0Mm, int Y0Mm, int X1Mm, int Y1Mm, bool bBendLate, bool bRemove) const
{
	const std::shared_ptr<const wb::Snapshot> S = Snapshot();
	if (!S || !S->map || !S->map->content) { return wb::Command(); }
	wb::tool::DragOptions Options;
	Options.bend_late = bBendLate;
	const wb::tool::Node A = wb::tool::nearest_node(X0Mm, Y0Mm), B = wb::tool::nearest_node(X1Mm, Y1Mm);
	return bRemove ? wb::tool::drag_remove(S->map->map, A, B, Options) : wb::tool::drag_track(S->map->map, *S->map->content, A, B, Options);
}

wb::Command FWbUiSimHost::Platform(int TileX, int TileY, bool bNorthSouth, int Length) const
{
	const std::shared_ptr<const wb::Snapshot> S = Snapshot();
	if (!S || !S->map) { return wb::Command(); }
	return wb::tool::platform(S->map->map, TileX, TileY, bNorthSouth ? wb::kAxisNS : wb::kAxisEW, Length);
}

wb::Command FWbUiSimHost::Depot(int TileX, int TileY, int EntryEdge) const
{
	const std::shared_ptr<const wb::Snapshot> S = Snapshot();
	if (!S || !S->map) { return wb::Command(); }
	return wb::tool::depot(S->map->map, TileX, TileY, wb::Edge(EntryEdge & 3));
}

bool FWbUiSimHost::Save(std::vector<wb::u8>& Out) const
{
	if (!Sim_) { return false; }
	Sim_->save_state(Out);
	return !Out.empty();
}

bool FWbUiSimHost::TrainPoint(const wb::Snapshot& S, wb::u32 TrainId, double BehindM, double OutPos[3], double OutDir[3])
{
	if (!S.map)
	{
		return false;
	}
	for (const wb::present::TrainView& T : S.trains)
	{
		if (T.id == TrainId)
		{
			wb::present::RailSample Sample;
			wb::present::pose_point(S.map->map, T, 1.0, BehindM, Sample);
			OutPos[0] = Sample.pos.x; OutPos[1] = Sample.pos.y; OutPos[2] = Sample.pos.z;
			OutDir[0] = Sample.tangent.x; OutDir[1] = Sample.tangent.y; OutDir[2] = Sample.tangent.z;
			return true;
		}
	}
	return false;
}

std::string FWbUiSimHost::WhyProblem(const wb::PlanProblem& Problem) { return wb::why_problem(Problem); }

std::string FWbUiSimHost::WhyTrain(const wb::Snapshot& S, wb::u32 TrainId)
{
	for (const wb::present::TrainView& T : S.trains) { if (T.id == TrainId) { return wb::why_train(S, T); } }
	return std::string();
}

std::string FWbUiSimHost::TrainName(const wb::Snapshot& S, wb::u32 TrainId) { return wb::train_name(S, TrainId); }

std::string FWbUiSimHost::PlaceName(const wb::Snapshot& S, wb::PlaceRef P) { return wb::place_name(S, P); }
std::string FWbUiSimHost::WhyFlow(const wb::Snapshot& S, const wb::FlowView& F) { return wb::why_flow(S, F); }
std::string FWbUiSimHost::WhyWaiting(const wb::Snapshot& S, wb::u32 StationId, wb::u8 Cargo, const wb::WaitingGroup& G) { return wb::why_waiting(S, StationId, Cargo, G); }
bool FWbUiSimHost::PlaceCentre(const wb::Snapshot& S, wb::PlaceRef P, double& OutX, double& OutY) { return wb::present::place_centre(S, P, OutX, OutY); }
std::string FWbUiSimHost::NewsFirstArrival(const wb::Snapshot& S, const wb::Event& E) { return wb::news_first_arrival(S, E); }
void FWbUiSimHost::UpdateObjectChunks(wb::present::ObjectChunks& Chunks, const wb::Map& Map) { Chunks.update(Map); }

namespace
{
	// Every directed piece reachable from Starts (both ways along each), and the tiles where the track ends.
	void ReachTrack(const wb::Map& Map, const std::vector<wb::PieceRef>& Starts, std::unordered_set<wb::PieceRef>& Seen, std::vector<uint32_t>& Ends, size_t Cap)
	{
		std::deque<wb::PieceRef> Todo;
		for (wb::PieceRef R : Starts)
		{
			for (wb::PieceRef D : { R, wb::ref_reverse(R) }) { if (Seen.insert(D).second) { Todo.push_back(D); } }
		}
		wb::RefList Next;
		while (!Todo.empty() && Seen.size() < Cap)
		{
			const wb::PieceRef R = Todo.front();
			Todo.pop_front();
			Next.n = 0;
			wb::successors(Map, R, Next);
			if (Next.n == 0) { Ends.push_back(wb::ref_tile(R)); }
			for (int i = 0; i < Next.n; ++i)
			{
				for (wb::PieceRef D : { Next.v[i], wb::ref_reverse(Next.v[i]) }) { if (Seen.insert(D).second) { Todo.push_back(D); } }
			}
		}
	}
}

bool FWbUiSimHost::LostGap(const wb::Snapshot& S, uint32_t TrainId, double& OutX, double& OutY)
{
	if (!S.map) { return false; }
	const wb::Map& Map = S.map->map;
	const wb::present::TrainView* T = nullptr;
	for (const wb::present::TrainView& V : S.trains) { if (V.id == TrainId) { T = &V; break; } }
	if (!T || T->path.empty() || T->next_station == wb::kNoId) { return false; }
	const wb::StationView* St = nullptr;
	for (const wb::StationView& V : S.map->stations) { if (V.id == T->next_station) { St = &V; break; } }
	if (!St) { return false; }
	const size_t Cap = 400000;      // directed pieces: a big network, searched in a few milliseconds
	std::unordered_set<wb::PieceRef> FromTrain, FromStation;
	std::vector<uint32_t> TrainEnds, StationEnds;
	ReachTrack(Map, { T->path[std::min<size_t>(T->head_idx, T->path.size() - 1)].ref }, FromTrain, TrainEnds, Cap);
	std::vector<wb::PieceRef> Platforms;
	for (uint32_t Tile : St->tiles)
	{
		const wb::Tile& Ti = Map.tile_at(Tile);
		for (int p = 0; p < wb::kPieceCount; ++p) { if ((Ti.track & (1u << p)) != 0) { Platforms.push_back(wb::make_ref(Tile, wb::kLayerSurface, static_cast<wb::Piece>(p), 0)); } }
	}
	if (Platforms.empty()) { return false; }
	ReachTrack(Map, Platforms, FromStation, StationEnds, Cap);
	for (wb::PieceRef R : Platforms) { if (FromTrain.count(R) != 0) { return false; } }      // they join: no gap to show
	if (TrainEnds.empty() || StationEnds.empty()) { return false; }
	if (TrainEnds.size() > 4000) { TrainEnds.resize(4000); }
	if (StationEnds.size() > 4000) { StationEnds.resize(4000); }
	int64_t Best = -1;
	uint32_t Ba = 0, Bb = 0;
	for (uint32_t A : TrainEnds)
	{
		const int64_t Ax = Map.tile_x(A), Ay = Map.tile_y(A);
		for (uint32_t B : StationEnds)
		{
			const int64_t Dx = Ax - Map.tile_x(B), Dy = Ay - Map.tile_y(B);
			const int64_t D2 = Dx * Dx + Dy * Dy;
			if (Best < 0 || D2 < Best) { Best = D2; Ba = A; Bb = B; }
		}
	}
	const double Tile = wb::kTileMm / 1000.0;
	OutX = ((Map.tile_x(Ba) + Map.tile_x(Bb)) * 0.5 + 0.5) * Tile;
	OutY = ((Map.tile_y(Ba) + Map.tile_y(Bb)) * 0.5 + 0.5) * Tile;
	return true;
}

bool FWbUiSimHost::StationsJoin(const wb::Snapshot& S, uint32_t StationA, uint32_t StationB)
{
	if (!S.map) { return false; }
	const wb::Map& Map = S.map->map;
	auto PlatformsOf = [&](uint32_t Id, std::vector<wb::PieceRef>& Out)
	{
		for (const wb::StationView& V : S.map->stations)
		{
			if (V.id != Id) { continue; }
			for (uint32_t Tile : V.tiles)
			{
				const wb::Tile& Ti = Map.tile_at(Tile);
				for (int p = 0; p < wb::kPieceCount; ++p) { if ((Ti.track & (1u << p)) != 0) { Out.push_back(wb::make_ref(Tile, wb::kLayerSurface, static_cast<wb::Piece>(p), 0)); } }
			}
		}
	};
	std::vector<wb::PieceRef> A, B;
	PlatformsOf(StationA, A);
	PlatformsOf(StationB, B);
	if (A.empty() || B.empty()) { return false; }
	std::unordered_set<wb::PieceRef> Seen;
	std::vector<uint32_t> Ends;
	ReachTrack(Map, A, Seen, Ends, 400000);
	for (wb::PieceRef R : B) { if (Seen.count(R) != 0 || Seen.count(wb::ref_reverse(R)) != 0) { return true; } }
	return false;
}

namespace
{
	// The core takes the crash rule as SetRules a1 (2 on, 1 off) since api 25.14; an older core has only a0.
	template <typename TN> wb::Command WbUiRules(TN Signalling, TN Crashes)
	{
		if constexpr (requires { wb::cmd::set_rules(Signalling, Crashes); }) { return wb::cmd::set_rules(Signalling, Crashes); }
		else { return wb::cmd::set_rules(Signalling); }
	}
}

void FWbUiSimHost::SetCrashes(bool bOn)
{
	if (!Sim_) { return; }
	Submit(WbUiRules(wb::i32(Sim_->world().signalling), wb::i32(bOn ? 2 : 1)));
}
