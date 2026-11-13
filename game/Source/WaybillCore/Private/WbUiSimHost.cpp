#include "WbUiSimHost.h"

#include "wb/present/pose.h"

FWbUiSimHost::FWbUiSimHost() = default;
FWbUiSimHost::~FWbUiSimHost() = default;

bool FWbUiSimHost::Start(const std::string& ObjectsText, const std::string& VehiclesText, const std::string& MapText, std::string& Err, const std::string& CargoText, const std::string& BridgesText)
{
	auto Building = std::make_shared<wb::Content>();
	// rail: cargo before the vehicles (a capacity names a cargo), as wb::load_content_dir does
	if ((!CargoText.empty() && !wb::load_cargo_text(CargoText, *Building, &Err)) || (!BridgesText.empty() && !wb::load_bridges_text(BridgesText, *Building, &Err)))
	{
		return false;
	}
	if (!wb::load_objects_text(ObjectsText, *Building, &Err) || !wb::load_vehicles_text(VehiclesText, *Building, &Err))
	{
		return false;
	}
	wb::finish_content(*Building);
	auto NewSim = std::make_unique<wb::Sim>(wb::ContentPtr(Building));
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
