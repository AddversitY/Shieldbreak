// Native anim instance for the mannequin, so the body can blend without an Animation Blueprint asset.
// UShieldbreakBodyAnimator still picks the locomotion sequence; this instance cross-fades from the previous one
// (no more pops on direction changes) and bends the spine to the aim pitch, so bots and remote players look and
// point their gun where they shoot. On top of that it layers one-shot actions (grenade throw, melee, reload, equip)
// over the upper body, from spine_01 up, fading in and out; the first-person arms use the same instance.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Visuals/ShieldbreakBodyContact.h"
#include "ShieldbreakBodyAnimInstance.generated.h"

class UAnimSequenceBase;

/** Grip fingers (index, middle, ring, pinky, thumb; joints _01.._03), the order every per-joint curl array uses. */
struct FShieldbreakGripPose;

namespace ShieldbreakGrip
{
	constexpr int32 NumJoints = 15;
	inline const TCHAR* const LeftBones[NumJoints] = {
		TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l"), TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("middle_03_l"),
		TEXT("ring_01_l"), TEXT("ring_02_l"), TEXT("ring_03_l"), TEXT("pinky_01_l"), TEXT("pinky_02_l"), TEXT("pinky_03_l"),
		TEXT("thumb_01_l"), TEXT("thumb_02_l"), TEXT("thumb_03_l") };
	inline const TCHAR* const RightBones[NumJoints] = {
		TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r"), TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r"),
		TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r"), TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r"),
		TEXT("thumb_01_r"), TEXT("thumb_02_r"), TEXT("thumb_03_r") };
	/** The left hand's forend wrap at sb.FPFingerCurl 1 (degrees, toward the palm), before contact correction. */
	inline constexpr float LeftNominal[NumJoints] = { 30.f, 55.f, 35.f, 38.f, 60.f, 38.f, 42.f, 62.f, 40.f, 48.f, 62.f, 40.f, 8.f, 18.f, 18.f };
	/** cm from a finger's _03 joint to its tip. */
	inline constexpr float TipLength[5] = { 2.0f, 2.1f, 2.0f, 1.8f, 2.2f };
}

USTRUCT()
struct SHIELDBREAK_API FShieldbreakBodyAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FShieldbreakBodyAnimProxy() = default;
	explicit FShieldbreakBodyAnimProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}
	float GetCyclePhase() const;

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	struct FTrack
	{
		const UAnimSequenceBase* Animation = nullptr;
		float Time = 0.f;
		float PlayRate = 1.f;
		bool bLoop = true;
		const UAnimSequenceBase* Directions[4] = {};
		FVector4 Weights = FVector4(1.f, 0.f, 0.f, 0.f);
		bool bDirectional = false;
	};

	static void Advance(FTrack& Track, float DeltaSeconds);
	static void Sample(const FTrack& Track, FPoseContext& Output);
	/** Holds the root bone at its ref pose, so clips with root motion play in place. */
	static void LockRoot(FPoseContext& Output);
	void ApplyAction(FPoseContext& Output) const;
	void ApplyAimPitch(FPoseContext& Output) const;
	/** Crouch-slide: tips the hips back by SlideLean degrees about AimAxis and drops the pelvis, turns the spine back up
	 *  part of the way so the torso and gun stay pointed ahead, then a two-bone IK keeps both feet on the floor: the
	 *  left reaches out ahead (feet first), the right stays folded under. */
	void ApplySlideLean(FPoseContext& Output) const;
	/** Third person, standing still: turns the hips and legs back against the capsule's turn (TurnYaw) and the spine
	 *  forward again, so the feet stay planted while the upper body follows the aim. */
	void ApplyTurnInPlace(FPoseContext& Output) const;
	/** Third person: the lean into acceleration and the hit flinch (rotation vectors, component space) spread over the
	 *  spine, plus the head's own snap on a head hit. */
	void ApplyBodyLeanAndFlinch(FPoseContext& Output) const;
	/** Third person: react to cover after aiming, before fitting the gun and support hand. */
	void ApplyBodyContact(FPoseContext& Output) const;
	/** Third person: drops the pelvis for the lower foot (stairs, slopes) and the landing, then a two-bone IK puts each
	 *  foot on its own floor height, tipped to the floor's slope, and lifts it for a turn-in-place step. */
	void ApplyFootPlacement(FPoseContext& Output) const;
	/** Fits the right index finger to the trigger, bending into the guard's opening. */
	void ApplyTriggerFinger(FPoseContext& Output) const;
	/** First-person grenade throw: moves the left shoulder to LeftShoulderTarget (the arms' rig holds it far right of
	 *  the eye), curls the left fingers round the grenade, then a two-bone IK puts hand_l at LeftHandTarget with the
	 *  elbow toward LeftElbowPole and flexes the wrist (all component space). */
	void ApplyLeftArm(FPoseContext& Output) const;
	/** Two-bone IK of the left arm so hand_l reaches SupportTarget (component space); the hand keeps its animated
	 *  component-space rotation, so it still holds the gun the way the rifle idle does. */
	void ApplySupportHand(FPoseContext& Output) const;
	/** Turns each grip-finger joint of one hand toward that hand's palm by Curls (degrees, negative opens) on top of the
	 *  pose, scaled by Weight. The right index finger is left to ApplyTriggerFinger. */
	void ApplyFingerCurls(FPoseContext& Output, bool bLeft, const float* Curls, float Weight) const;
	/** Posed grips: the fingers take the grip's own joint rotations (the metacarpals their rest ones, as it was posed). */
	void ApplyGripFingers(FPoseContext& Output, const FShieldbreakGripPose& Grip, float Weight, bool bMetacarpalsOnly = false) const;
	/** Posed grips: puts weapon_r, and so the gun, exactly where the right hand's grip holds it. */
	void ApplyGunInHand(FPoseContext& Output) const;

	FTrack Current;
	FTrack Previous;
	/** The one-shot action layered over the upper body (Animation null when none). */
	FTrack Action;
	FTrack PreviousAction;
	float ActionTransition = 1.f;
	FVector4 TargetWeights = FVector4(1.f, 0.f, 0.f, 0.f);
	float TargetPlayRate = 1.f;
	float ActionWeight = 0.f;
	float ActionBlendIn = 0.1f;
	float ActionBlendOut = 0.2f;
	int32 SeenActionRequest = 0;
	/** Weight of Current; Previous fades out as it reaches 1. */
	float BlendAlpha = 1.f;
	float BlendTime = 0.18f;
	int32 SeenRequest = -1;
	float AimPitch = 0.f;
	float TargetAimPitch = 0.f;
	float SlideLean = 0.f;
	float TargetSlideLean = 0.f;
	FVector SlideDirection = FVector::ZeroVector;
	FVector AimAxis = FVector::RightVector;
	/** Shot recoil on the upper body: extra spine pitch (degrees) springing back to 0. */
	float KickPitch = 0.f;
	float KickVelocity = 0.f;
	float SeenKickTotal = 0.f;
	/** Hit flinch: torso and head rotation vectors (radians, component space) on a 7 Hz spring. */
	FVector Flinch = FVector::ZeroVector;
	FVector FlinchVelocity = FVector::ZeroVector;
	FVector HeadFlinch = FVector::ZeroVector;
	FVector HeadFlinchVelocity = FVector::ZeroVector;
	FVector SeenFlinchTotal = FVector::ZeroVector;
	FVector SeenHeadFlinchTotal = FVector::ZeroVector;
	FVector BodyLean = FVector::ZeroVector;
	FShieldbreakBodyContactPose BodyContact;
	float TurnYaw = 0.f;
	float FootWeight = 0.f;
	float FootOffset[2] = {};
	FVector FootNormal[2] = { FVector::UpVector, FVector::UpVector };
	float FootLift[2] = {};
	float PelvisDrop = 0.f;
	float TriggerWeight = 0.f;
	FVector TriggerTarget = FVector::ZeroVector;
	FVector TriggerForward = FVector::ForwardVector;
	float LeftArmWeight = 0.f;
	FVector LeftHandTarget = FVector::ZeroVector;
	FVector LeftElbowPole = FVector::ZeroVector;
	float LeftWristFlex = 0.f;
	FVector LeftShoulderTarget = FVector::ZeroVector;
	float LeftFingerCurl = 0.f;
	float LeftHandRoll = 0.f;
	const UAnimSequenceBase* GripAnimation = nullptr;
	float GripTime = 0.f;
	float SupportWeight = 0.f;
	FVector SupportTarget = FVector::ZeroVector;
	FVector SupportFingers = FVector::ForwardVector;
	FVector SupportPalmNormal = FVector::UpVector;
	float SupportCurl = 0.f;
	/** Per-joint finger curls from the game thread's contact solve (UShieldbreakBodyAnimator::SolveGripContact). */
	float LeftCurls[ShieldbreakGrip::NumJoints] = {};
	float RightCurls[ShieldbreakGrip::NumJoints] = {};
	bool bLeftCurls = false;
	float RightCurlWeight = 0.f;
	/** Posed grips (static data); null uses the curls above. */
	const FShieldbreakGripPose* RightGrip = nullptr;
	const FShieldbreakGripPose* LeftGripPose = nullptr;
	float LeftGripPoseWeight = 0.f;
	bool bSupportInGun = false;
	FVector SupportShoulder = FVector::ZeroVector;
	FVector SupportElbow = FVector::ZeroVector;
	/** The last base pose (local bone transforms, before actions and aim), and whether the current cross-fade starts
	 *  from it: a pose change that interrupts a cross-fade fades from what was on screen instead of popping. */
	TArray<FTransform> LastBasePose;
	bool bFadeFromSnapshot = false;
};

UCLASS(Transient, NotBlueprintable)
class SHIELDBREAK_API UShieldbreakBodyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Switch to Animation, cross-fading from what plays now. Calling it again with the same animation does nothing. */
	void PlayPose(UAnimSequenceBase* Animation, bool bLoop);
	/** Shared gait phase and continuous forward/back/left/right blending. */
	void PlayDirectionalPose(UAnimSequenceBase* Forward, UAnimSequenceBase* Backward,
		UAnimSequenceBase* Left, UAnimSequenceBase* Right, const FVector2D& Direction);
	void SetPosePlayRate(float InPlayRate) { PlayRate = InPlayRate; }
	/** Aim pitch in degrees (up is positive) and the pitch axis (the character's right) in mesh component space. */
	void SetAim(float InPitch, const FVector& InAxisComponentSpace) { AimPitch = InPitch; AimAxis = InAxisComponentSpace; }

	/** Crouch-slide lean in degrees (0 = none); the proxy eases toward it. */
	void SetSlideLean(float Degrees) { SlideLeanDegrees = Degrees; }
	/** Which way the slide goes, in component space: the hips tip back from it and the feet lead into it. */
	void SetSlideDirection(const FVector& InComponentSpace) { SlideDirection = InComponentSpace; }
	UAnimSequenceBase* GetPoseAnimation() const { return RequestedAnimation; }
	float GetAimPitch() const { return AimPitch; }
	/** Diagnostic snapshot; completes any in-flight animation work before reading. */
	float GetLocomotionPhase() const { return GetProxyOnGameThread<FShieldbreakBodyAnimProxy>().GetCyclePhase(); }

	/** First-person arms: Weight 0-1 of curling the index finger onto the gun's trigger, at Target in hand_r bone
	 *  space. 0 leaves the finger as the animation has it. */
	void SetTriggerFinger(float Weight, const FVector& TargetInHandSpace, const FVector& ForwardInHandSpace = FVector::ZeroVector)
	{
		TriggerWeight = Weight; TriggerTarget = TargetInHandSpace;
		if (!ForwardInHandSpace.IsNearlyZero()) { TriggerForward = ForwardInHandSpace; }
	}
	const FVector& GetTriggerTarget() const { return TriggerTarget; }
	/** First-person rifles: Weight 0-1 of reaching the left hand (hand_l) to Target in component space (the gun's
	 *  SupportHand socket). 0 leaves the arm as the animation has it. */
	void SetSupportHand(float Weight, const FVector& PalmComponentSpace, const FVector& FingersComponentSpace, const FVector& PalmNormalComponentSpace,
		float Curl)
	{
		SupportWeight = Weight;
		SupportTarget = PalmComponentSpace;
		SupportFingers = FingersComponentSpace;
		SupportPalmNormal = PalmNormalComponentSpace;
		SupportCurl = Curl;
		bSupportInGun = false;
	}
	/** After SetSupportHand: its target is in weapon_r's space, so the hand is placed on the gun's pose of the same
	 *  frame instead of the last one. */
	void SetSupportInGunSpace() { bSupportInGun = true; }
	bool IsSupportInGunSpace() const { return bSupportInGun; }
	/** First person: where the support arm's shoulder sits and which way its elbow points (component space; zero leaves
	 *  them as the animation has them). */
	void SetSupportArm(const FVector& Shoulder, const FVector& Elbow) { SupportShoulder = Shoulder; SupportElbow = Elbow; }
	/** The posed grips of the held gun (null: none). LeftWeight fades the left fingers toward the curls (reloads). */
	void SetGripPoses(const FShieldbreakGripPose* Right, const FShieldbreakGripPose* Left, float LeftWeight)
	{
		RightGrip = Right; LeftGripPose = Left; LeftGripPoseWeight = LeftWeight;
	}
	const FVector& GetSupportTarget() const { return SupportTarget; }
	const FVector& GetSupportFingers() const { return SupportFingers; }
	const FVector& GetSupportPalmNormal() const { return SupportPalmNormal; }
	float GetSupportCurl() const { return SupportCurl; }
	/** Contact-solved finger curls (ShieldbreakGrip order, degrees). Left: replaces the nominal wrap while the support
	 *  hand holds (null = nominal x Curl). Right: added to the pose's own fingers with Weight. */
	void SetLeftFingerCurls(const float* Curls)
	{
		bLeftCurls = Curls != nullptr;
		if (Curls) { FMemory::Memcpy(LeftCurls, Curls, sizeof(LeftCurls)); }
	}
	void SetRightFingerCurls(const float* Curls, float Weight)
	{
		RightCurlWeight = Curls ? Weight : 0.f;
		if (Curls) { FMemory::Memcpy(RightCurls, Curls, sizeof(RightCurls)); }
	}

	/** First-person arms, grenade throw: Weight 0-1 of driving the left arm. The shoulder moves to ShoulderTarget, the
	 *  hand goes to HandTarget with the elbow bent toward ElbowPole (all mesh component space), the wrist flexes by
	 *  WristFlex degrees about the elbow's hinge and the fingers curl in by FingerCurl (1 = a grip round a grenade).
	 *  Grip, when set, first takes that clip's finger pose at GripTime. */
	void SetLeftArm(float Weight, const FVector& ShoulderTarget, const FVector& HandTarget, const FVector& ElbowPole, float WristFlex,
		float FingerCurl, UAnimSequenceBase* Grip, float InGripTime)
	{
		LeftArmWeight = Weight; LeftShoulderTarget = ShoulderTarget; LeftHandTarget = HandTarget; LeftElbowPole = ElbowPole;
		LeftWristFlex = WristFlex; LeftFingerCurl = FingerCurl; LeftGrip = Grip; LeftGripTime = InGripTime;
	}
	/** Grenade throw: degrees the left hand turns about the forearm (to show the grenade in it rather than the back of the hand). */
	void SetLeftHandRoll(float Degrees) { LeftHandRoll = Degrees; }

	/** A shot: rocks the upper body back by an amount that scales with Strength (about 0.6-2). */
	void AddFireKick(float Strength) { KickTotal += Strength; }

	/** A bullet hit: spin velocity impulses (radians per second, component space rotation vectors) for the torso and
	 *  the head, which spring back over about half a second. */
	void AddHitFlinch(const FVector& TorsoImpulse, const FVector& HeadImpulse) { FlinchTotal += TorsoImpulse; HeadFlinchTotal += HeadImpulse; }
	/** Lean into the body's acceleration: a rotation vector (radians, component space) spread over the spine. */
	void SetBodyLean(const FVector& RotationVector) { BodyLeanVector = RotationVector; }
	/** The body animator supplies this on the game thread. First-person arms keep the identity pose. */
	void SetBodyContact(const FShieldbreakBodyContactPose& InPose) { BodyContact = InPose; }
	const FShieldbreakBodyContactPose& GetBodyContact() const { return BodyContact; }
	/** Turn in place: degrees the hips and legs are turned against the capsule (the spine turns back by as much). */
	void SetTurnInPlace(float YawDegrees) { TurnYawDegrees = YawDegrees; }
	/** Foot placement, Weight 0-1: each foot's floor height relative to the capsule's base (cm, up positive), its floor
	 *  normal (component space), a lift (cm, for a turn-in-place step), and an extra pelvis drop (cm, down negative:
	 *  the landing). Index 0 is the left foot. */
	void SetFootPlacement(float Weight, const float Offsets[2], const FVector Normals[2], const float Lifts[2], float ExtraPelvisDrop)
	{
		FootWeight = Weight; PelvisDropCm = ExtraPelvisDrop;
		for (int32 Side = 0; Side < 2; ++Side) { FootOffsets[Side] = Offsets[Side]; FootNormals[Side] = Normals[Side]; FootLifts[Side] = Lifts[Side]; }
	}
	float GetTurnInPlace() const { return TurnYawDegrees; }

	/** Plays Animation once over the upper body, from StartTime (s) at PlayRate, then fades back to the pose. */
	void PlayAction(UAnimSequenceBase* Animation, float StartTime = 0.f, float InPlayRate = 1.f);
	/** The action playing now (game-thread view: cleared once its time is up), or null. */
	UAnimSequenceBase* GetActionAnimation() const;
	int32 GetActionCount() const { return ActionRequestCount; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FShieldbreakBodyAnimProxy(this); }

private:
	friend struct FShieldbreakBodyAnimProxy;

	/** Held here so the sequences the worker thread samples stay loaded. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> RequestedAnimation;
	/** The one still fading out. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> FadingAnimation;
	UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequenceBase>> DirectionalAnimations;
	UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequenceBase>> FadingDirectionalAnimations;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> FadingActionAnimation;
	FVector4 DirectionWeights = FVector4(1.f, 0.f, 0.f, 0.f);
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> ActionAnimation;
	float ActionStartTime = 0.f;
	float ActionPlayRate = 1.f;
	/** World time the action ends (for GetActionAnimation). */
	double ActionEndWorldTime = 0.0;
	int32 ActionRequestCount = 0;
	bool bRequestedLoop = true;
	int32 RequestCount = 0;
	float PlayRate = 1.f;
	float AimPitch = 0.f;
	float SlideLeanDegrees = 0.f;
	FVector SlideDirection = FVector::ZeroVector;
	FVector AimAxis = FVector::RightVector;
	/** Sum of every AddFireKick strength; the proxy applies the difference since its last update. */
	float KickTotal = 0.f;
	/** Sums of every AddHitFlinch impulse (same scheme as KickTotal). */
	FVector FlinchTotal = FVector::ZeroVector;
	FVector HeadFlinchTotal = FVector::ZeroVector;
	FVector BodyLeanVector = FVector::ZeroVector;
	FShieldbreakBodyContactPose BodyContact;
	float TurnYawDegrees = 0.f;
	float FootWeight = 0.f;
	float FootOffsets[2] = {};
	FVector FootNormals[2] = { FVector::UpVector, FVector::UpVector };
	float FootLifts[2] = {};
	float PelvisDropCm = 0.f;
	float TriggerWeight = 0.f;
	FVector TriggerTarget = FVector::ZeroVector;
	FVector TriggerForward = FVector::ForwardVector;
	float LeftArmWeight = 0.f;
	FVector LeftHandTarget = FVector::ZeroVector;
	FVector LeftElbowPole = FVector::ZeroVector;
	float LeftWristFlex = 0.f;
	FVector LeftShoulderTarget = FVector::ZeroVector;
	float LeftFingerCurl = 0.f;
	float LeftHandRoll = 0.f;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> LeftGrip;
	float LeftGripTime = 0.f;
	float SupportWeight = 0.f;
	FVector SupportTarget = FVector::ZeroVector;
	FVector SupportFingers = FVector::ForwardVector;
	FVector SupportPalmNormal = FVector::UpVector;
	float SupportCurl = 0.f;
	float LeftCurls[ShieldbreakGrip::NumJoints] = {};
	float RightCurls[ShieldbreakGrip::NumJoints] = {};
	bool bLeftCurls = false;
	float RightCurlWeight = 0.f;
	const FShieldbreakGripPose* RightGrip = nullptr;
	const FShieldbreakGripPose* LeftGripPose = nullptr;
	float LeftGripPoseWeight = 0.f;
	bool bSupportInGun = false;
	FVector SupportShoulder = FVector::ZeroVector;
	FVector SupportElbow = FVector::ZeroVector;
};
