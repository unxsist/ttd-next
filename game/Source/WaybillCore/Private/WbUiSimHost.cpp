#include "WbUiSimHost.h"
#include "wb/present/why.h"

#include "wb/present/pose.h"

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
