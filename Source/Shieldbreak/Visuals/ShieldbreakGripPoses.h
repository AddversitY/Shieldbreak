#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

/**
 * How one hand holds one gun, posed on the real glove and gun by Art/blender/pose_grips.py (ShieldbreakGripPoses.inl).
 * Location/Rotation: the gun in hand_r's space for the right hand, hand_l in the gun's space for the left.
 */
struct FShieldbreakGripPose
{
	const TCHAR* Mesh;
	bool bLeft;
	float Location[3];
	float Rotation[4];
	/** Local rotations of the finger joints, in ShieldbreakGrip bone order. */
	float Fingers[15][4];

	FTransform GetTransform() const { return FTransform(ToQuat(Rotation), FVector(Location[0], Location[1], Location[2])); }
	FQuat GetFinger(int32 Joint) const { return ToQuat(Fingers[Joint]); }

	/** The hold for a gun mesh (its _NoMag version shares it), or null when it has none. Static data: safe on any thread. */
	static const FShieldbreakGripPose* Find(const UStaticMesh* Gun, bool bLeft);

private:
	static FQuat ToQuat(const float (&Q)[4]) { return FQuat(Q[0], Q[1], Q[2], Q[3]).GetNormalized(); }
};
