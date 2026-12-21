#include "ambientsound.h"
#include "trigsound.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool ok, char const * msg)
{
	std::printf("%-72s %s\n", msg, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}

}

int main()
{
	using AmbientSoundLogic::Decide_AI_Update;
	using AmbientSoundLogic::SourceKind;
	using AmbientSoundLogic::UpdateAction;

	Check(Decide_AI_Update(false, true, false, true, false, false) == UpdateAction::None, "inactive object does nothing");
	Check(Decide_AI_Update(true, false, false, true, false, false) == UpdateAction::None, "undown object does nothing");
	Check(Decide_AI_Update(true, true, true, true, false, false) == UpdateAction::None, "limbo object does nothing");
	Check(Decide_AI_Update(true, true, false, false, false, false) == UpdateAction::None, "object without type sound does nothing");
	Check(Decide_AI_Update(true, true, false, true, false, false) == UpdateAction::AttachTypeSound, "first eligible active update attaches type sound");
	Check(Decide_AI_Update(true, true, false, true, true, false) == UpdateAction::None, "finished one-shot does not replay");
	Check(Decide_AI_Update(true, true, false, true, false, true) == UpdateAction::UpdatePosition, "existing trigger/restored entry is kept and updated");
	Check(Decide_AI_Update(true, true, false, true, true, true) == UpdateAction::UpdatePosition, "active sound updates position");

	Check(AmbientSoundLogic::Should_Attach_Type_Sound(false, true), "attaches when empty and valid");
	Check(!AmbientSoundLogic::Should_Attach_Type_Sound(true, true), "never overwrites existing entry");
	Check(!AmbientSoundLogic::Should_Attach_Type_Sound(false, false), "invalid sound rejected");
	Check(AmbientSoundLogic::Should_Reset_On_Limbo(true), "active sound stopped by limbo allows re-entry restart");
	Check(!AmbientSoundLogic::Should_Reset_On_Limbo(false), "finished sound stays finished across limbo");

	TrigSound::Registry<int *> reg;
	std::vector<int> stopped;
	auto stop_fn = [&](int handle) { stopped.push_back(handle); };

	int obj1 = 1;
	int obj2 = 2;
	Coord c1(100, 200, 0);
	Coord c2(300, 400, 0);
	Check(!reg.Attach_Type_Ambient(nullptr, c1, static_cast<VocType>(5), 9), "type ambient rejects null target");
	reg.Record(&obj1, c1, static_cast<VocType>(5), 10);
	Check(!reg.Attach_Type_Ambient(&obj1, c2, static_cast<VocType>(6), 20), "type ambient does not overwrite trigger entry");
	Check(reg.Count() == 1 && reg.Items()[0].Sound == static_cast<VocType>(5) && reg.Items()[0].Source == SourceKind::Trigger, "trigger entry preserved");

	Check(reg.Attach_Type_Ambient(&obj2, c1, static_cast<VocType>(7), 21), "type ambient attaches to free object");
	Check(reg.Items()[1].Source == SourceKind::ObjectType, "type ambient records ObjectType source");
	Check(reg.Update_Target_Location(&obj2, c2) && reg.Items()[1].Location == c2, "moving object updates ambient location");
	Check(!reg.Attach_Type_Ambient(&obj2, c1, static_cast<VocType>(8), 22), "type ambient never duplicates on same object");

	reg.Replace_Target(&obj2, c1, static_cast<VocType>(9), 30, stop_fn);
	Check(stopped.size() == 1 && stopped[0] == 21 && reg.Items()[1].Sound == static_cast<VocType>(9) && reg.Items()[1].Source == SourceKind::Trigger, "trigger attach replaces type ambient cleanly");

	reg.Detach_Matching(true, [&obj2](int * t) { return(t == &obj2); }, stop_fn);
	Check(stopped.size() == 2 && stopped[1] == 30 && reg.Count() == 1, "limbo/delete stops and releases handle");

	std::printf("\n%s (%d failures)\n", Failures == 0 ? "PASSED" : "FAILED", Failures);
	return(Failures == 0 ? 0 : 1);
}
