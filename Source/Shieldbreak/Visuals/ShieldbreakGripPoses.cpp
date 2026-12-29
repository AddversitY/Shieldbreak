#include "Visuals/ShieldbreakGripPoses.h"

#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"

namespace ShieldbreakGripPosesPrivate
{
	TAutoConsoleVariable<int32> CVarGripPoses(TEXT("sb.GripPoses"), 1,
		TEXT("1: hands hold each gun in its own posed grip (Art/blender/pose_grips.py); 0: the older per-frame finger solve (re-equip after changing)."));

	const FShieldbreakGripPose Poses[] = {
#include "Visuals/ShieldbreakGripPoses.inl"
	};
}

const FShieldbreakGripPose* FShieldbreakGripPose::Find(const UStaticMesh* Gun, bool bLeft)
{
	using namespace ShieldbreakGripPosesPrivate;
	if (!Gun || CVarGripPoses.GetValueOnAnyThread() == 0)
	{
		return nullptr;
	}
	FString Name = Gun->GetName();
	Name.RemoveFromEnd(TEXT("_NoMag"));
	for (const FShieldbreakGripPose& Pose : Poses)
	{
		if (Pose.bLeft == bLeft && Name == Pose.Mesh)
		{
			return &Pose;
		}
	}
	return nullptr;
}
