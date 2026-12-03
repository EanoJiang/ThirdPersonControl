#include "EllieRetargetAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "ReferenceSkeleton.h"

namespace
{
	struct FRetargetBonePair
	{
		const TCHAR* Manny;
		const TCHAR* Ellie;
	};

	constexpr FRetargetBonePair BodyBonePairs[] = {
		{TEXT("pelvis"), TEXT("root")},
		{TEXT("spine_01"), TEXT("spinea")},
		{TEXT("spine_02"), TEXT("spineb")},
		{TEXT("spine_03"), TEXT("spinec")},
		{TEXT("spine_05"), TEXT("spined")},
		{TEXT("neck_01"), TEXT("neck")},
		{TEXT("neck_02"), TEXT("heada")},
		{TEXT("head"), TEXT("headb")},
		{TEXT("clavicle_l"), TEXT("l_clavicle")},
		{TEXT("upperarm_l"), TEXT("l_shoulder")},
		{TEXT("lowerarm_l"), TEXT("l_elbow")},
		{TEXT("hand_l"), TEXT("l_wrist")},
		{TEXT("thigh_l"), TEXT("l_upper_leg")},
		{TEXT("calf_l"), TEXT("l_knee")},
		{TEXT("foot_l"), TEXT("l_ankle")},
		{TEXT("ball_l"), TEXT("l_ball")},
		{TEXT("clavicle_r"), TEXT("r_clavicle")},
		{TEXT("upperarm_r"), TEXT("r_shoulder")},
		{TEXT("lowerarm_r"), TEXT("r_elbow")},
		{TEXT("hand_r"), TEXT("r_wrist")},
		{TEXT("thigh_r"), TEXT("r_upper_leg")},
		{TEXT("calf_r"), TEXT("r_knee")},
		{TEXT("foot_r"), TEXT("r_ankle")},
		{TEXT("ball_r"), TEXT("r_ball")}
	};

	constexpr const TCHAR* Sides[] = {TEXT("l"), TEXT("r")};
	constexpr const TCHAR* Fingers[] = {TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")};
	constexpr double DefaultLegScale = 0.954;

	void BuildReferenceComponentPose(const FReferenceSkeleton& Skeleton, TArray<FTransform>& ComponentPose)
	{
		const TArray<FTransform>& LocalPose = Skeleton.GetRefBonePose();
		ComponentPose.SetNumUninitialized(LocalPose.Num());
		for (int32 Bone = 0; Bone < LocalPose.Num(); ++Bone)
		{
			const int32 Parent = Skeleton.GetParentIndex(Bone);
			ComponentPose[Bone] = Parent == INDEX_NONE ? LocalPose[Bone] : LocalPose[Bone] * ComponentPose[Parent];
		}
	}

	struct FForearmBones
	{
		int32 Elbow = INDEX_NONE;
		int32 Wrist = INDEX_NONE;
		FVector WristAxis = FVector::ZeroVector;
	};

	struct FForearmCorrection
	{
		int32 Bone;
		int32 Side;
		double TwistFraction;
		bool bFollowWrist;
	};
}

struct FEllieRetargetAnimInstanceProxy final : FAnimInstanceProxy
{
	explicit FEllieRetargetAnimInstanceProxy(UAnimInstance* Instance)
		: FAnimInstanceProxy(Instance)
	{
	}

	void UpdateSnapshot(const USkeletalMeshComponent* Driver, const USkeletalMeshComponent* Target)
	{
		check(IsInGameThread());
		const USkeletalMesh* Manny = Driver ? Driver->GetSkeletalMeshAsset() : nullptr;
		const USkeletalMesh* Ellie = Target ? Target->GetSkeletalMeshAsset() : nullptr;
		if (CachedManny != Manny || CachedEllie != Ellie)
		{
			RebuildRetargetCache(Manny, Ellie);
		}

		if (Manny && Ellie)
		{
			SourceMannyCS = Driver->GetComponentSpaceTransforms();
		}
		else
		{
			SourceMannyCS.Reset();
		}
	}

	virtual bool Evaluate(FPoseContext& Output) override
	{
		if (EllieRefLocal.IsEmpty() || MannyRefCS.IsEmpty() || SourceMannyCS.Num() != MannyRefCS.Num())
		{
			Output.ResetToRefPose();
			return true;
		}

		LocalPose = EllieRefLocal;
		GlobalPose.SetNumUninitialized(LocalPose.Num());
		for (int32 Bone = 0; Bone < LocalPose.Num(); ++Bone)
		{
			const int32 Parent = EllieParentIndices[Bone];
			const int32 Source = EllieToManny[Bone];
			if (Source != INDEX_NONE)
			{
				const FQuat WorldRot = (SourceMannyCS[Source].GetRotation()
					* MannyRefCS[Source].GetRotation().Inverse() * EllieRefCS[Bone].GetRotation()).GetNormalized();
				LocalPose[Bone].SetRotation(Parent == INDEX_NONE ? WorldRot
					: (GlobalPose[Parent].GetRotation().Inverse() * WorldRot).GetNormalized());
				if (Parent == INDEX_NONE)
				{
					const FVector PelvisDelta = SourceMannyCS[Source].GetLocation() - MannyRefCS[Source].GetLocation();
					LocalPose[Bone].AddToTranslation(FVector(PelvisDelta.X * LegScale, PelvisDelta.Y * LegScale, PelvisDelta.Z));
				}
			}
			GlobalPose[Bone] = Parent == INDEX_NONE ? LocalPose[Bone] : LocalPose[Bone] * GlobalPose[Parent];
		}

		GroundFeet();
		CorrectForearms();

		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		for (const FCompactPoseBoneIndex CI : Output.Pose.ForEachBoneIndex())
		{
			const int32 MeshIdx = Bones.MakeMeshPoseIndex(CI).GetInt();
			if (LocalPose.IsValidIndex(MeshIdx))
			{
				Output.Pose[CI] = LocalPose[MeshIdx];
			}
		}
		return true;
	}

private:
	void RebuildRetargetCache(const USkeletalMesh* Manny, const USkeletalMesh* Ellie)
	{
		CachedManny = Manny;
		CachedEllie = Ellie;
		MannyRefCS.Reset();
		EllieRefLocal.Reset();
		if (!Manny || !Ellie)
		{
			return;
		}

		const FReferenceSkeleton& MannySkeleton = Manny->GetRefSkeleton();
		const FReferenceSkeleton& EllieSkeleton = Ellie->GetRefSkeleton();
		BuildReferenceComponentPose(MannySkeleton, MannyRefCS);
		BuildReferenceComponentPose(EllieSkeleton, EllieRefCS);
		EllieRefLocal = EllieSkeleton.GetRefBonePose();
		EllieToManny.Init(INDEX_NONE, EllieRefLocal.Num());
		EllieParentIndices.SetNumUninitialized(EllieRefLocal.Num());
		for (int32 Bone = 0; Bone < EllieRefLocal.Num(); ++Bone)
		{
			EllieParentIndices[Bone] = EllieSkeleton.GetParentIndex(Bone);
		}

		const auto MapBone = [&](FName Source, FName Target)
		{
			const int32 TargetIndex = EllieSkeleton.FindBoneIndex(Target);
			if (TargetIndex != INDEX_NONE)
			{
				EllieToManny[TargetIndex] = MannySkeleton.FindBoneIndex(Source);
			}
		};
		for (const FRetargetBonePair& Pair : BodyBonePairs)
		{
			MapBone(FName(Pair.Manny), FName(Pair.Ellie));
		}
		for (const TCHAR* Side : Sides)
		{
			for (const TCHAR* Finger : Fingers)
			{
				for (int32 Joint = 0; Joint < 3; ++Joint)
				{
					MapBone(FName(*FString::Printf(TEXT("%s_%02d_%s"), Finger, Joint + 1, Side)),
						FName(*FString::Printf(TEXT("%s_%s%c"), Side, Finger, TEXT("abc")[Joint])));
				}
			}
		}

		MannyFootL = MannySkeleton.FindBoneIndex(TEXT("foot_l"));
		MannyFootR = MannySkeleton.FindBoneIndex(TEXT("foot_r"));
		EllieAnkleL = EllieSkeleton.FindBoneIndex(TEXT("l_ankle"));
		EllieAnkleR = EllieSkeleton.FindBoneIndex(TEXT("r_ankle"));
		const int32 MannyThigh = MannySkeleton.FindBoneIndex(TEXT("thigh_l"));
		const int32 EllieThigh = EllieSkeleton.FindBoneIndex(TEXT("l_upper_leg"));
		LegScale = DefaultLegScale;
		if (MannyThigh != INDEX_NONE && MannyFootL != INDEX_NONE && EllieThigh != INDEX_NONE && EllieAnkleL != INDEX_NONE)
		{
			const double MannyLength = FVector::Distance(MannyRefCS[MannyThigh].GetLocation(), MannyRefCS[MannyFootL].GetLocation());
			const double EllieLength = FVector::Distance(EllieRefCS[EllieThigh].GetLocation(), EllieRefCS[EllieAnkleL].GetLocation());
			if (MannyLength > UE_SMALL_NUMBER && EllieLength > UE_SMALL_NUMBER)
			{
				LegScale = EllieLength / MannyLength;
			}
		}
		CacheForearms(EllieSkeleton);
	}

	void CacheForearms(const FReferenceSkeleton& RefSkeleton)
	{
		constexpr const TCHAR* TwistBones[] = {
			TEXT("twist_05"), TEXT("twist_05_offset"), TEXT("twist_06_offset"), TEXT("twist_07_offset"), TEXT("twist_08_offset")
		};
		constexpr double Fractions[] = {0.05, 0.21, 0.47, 0.73, 0.92};
		ForearmCorrections.Reset();
		for (int32 Side = 0; Side < UE_ARRAY_COUNT(Sides); ++Side)
		{
			const FString Prefix = FString(Sides[Side]) + TEXT("_");
			FForearmBones& Arm = Forearms[Side];
			Arm.Elbow = RefSkeleton.FindBoneIndex(FName(*(Prefix + TEXT("elbow"))));
			Arm.Wrist = RefSkeleton.FindBoneIndex(FName(*(Prefix + TEXT("wrist"))));
			if (Arm.Elbow == INDEX_NONE || Arm.Wrist == INDEX_NONE)
			{
				continue;
			}
			Arm.WristAxis = EllieRefLocal[Arm.Wrist].GetTranslation().GetSafeNormal();
			if (!Arm.WristAxis.IsNearlyZero())
			{
				for (int32 Twist = 0; Twist < UE_ARRAY_COUNT(TwistBones); ++Twist)
				{
					const int32 Bone = RefSkeleton.FindBoneIndex(FName(*(Prefix + TwistBones[Twist])));
					if (Bone != INDEX_NONE && EllieParentIndices[Bone] != INDEX_NONE)
					{
						ForearmCorrections.Add({Bone, Side, Fractions[Twist], false});
					}
				}
			}
			const int32 Roll = RefSkeleton.FindBoneIndex(FName(*(Prefix + TEXT("roll_03"))));
			if (Roll != INDEX_NONE && EllieParentIndices[Roll] != INDEX_NONE)
			{
				ForearmCorrections.Add({Roll, Side, 0.0, true});
			}
		}
		ForearmCorrections.Sort([](const FForearmCorrection& A, const FForearmCorrection& B) { return A.Bone < B.Bone; });
	}

	void GroundFeet()
	{
		if (MannyFootL == INDEX_NONE || MannyFootR == INDEX_NONE || EllieAnkleL == INDEX_NONE || EllieAnkleR == INDEX_NONE)
		{
			return;
		}
		const double MannyMinFootDeltaZ = FMath::Min(
			SourceMannyCS[MannyFootL].GetLocation().Z - MannyRefCS[MannyFootL].GetLocation().Z,
			SourceMannyCS[MannyFootR].GetLocation().Z - MannyRefCS[MannyFootR].GetLocation().Z);
		const double EllieMinFootDeltaZ = FMath::Min(
			GlobalPose[EllieAnkleL].GetLocation().Z - EllieRefCS[EllieAnkleL].GetLocation().Z,
			GlobalPose[EllieAnkleR].GetLocation().Z - EllieRefCS[EllieAnkleR].GetLocation().Z);
		const FVector Correction(0.0, 0.0, MannyMinFootDeltaZ - EllieMinFootDeltaZ);
		LocalPose[0].AddToTranslation(Correction);
		for (FTransform& Global : GlobalPose)
		{
			Global.AddToTranslation(Correction);
		}
	}

	void CorrectForearms()
	{
		if (ForearmCorrections.IsEmpty())
		{
			return;
		}
		FQuat Twists[UE_ARRAY_COUNT(Sides)] = {FQuat::Identity, FQuat::Identity};
		FTransform ElbowCS[UE_ARRAY_COUNT(Sides)];
		FTransform WristCS[UE_ARRAY_COUNT(Sides)];
		for (int32 Side = 0; Side < UE_ARRAY_COUNT(Sides); ++Side)
		{
			const FForearmBones& Arm = Forearms[Side];
			if (Arm.Elbow == INDEX_NONE || Arm.Wrist == INDEX_NONE)
			{
				continue;
			}
			ElbowCS[Side] = GlobalPose[Arm.Elbow];
			WristCS[Side] = GlobalPose[Arm.Wrist];
			if (!Arm.WristAxis.IsNearlyZero())
			{
				const FQuat WristDelta = (LocalPose[Arm.Wrist].GetRotation()
					* EllieRefLocal[Arm.Wrist].GetRotation().Inverse()).GetNormalized();
				FQuat Swing;
				FQuat& Twist = Twists[Side];
				WristDelta.ToSwingTwist(Arm.WristAxis, Swing, Twist);
				Twist.Normalize();
				if (Twist.W < 0.0)
				{
					Twist = Twist * -1.0;
				}
			}
		}

		// Walk in parent order so each correction uses its parent's updated component transform.
		int32 NextCorrection = 0;
		for (int32 Bone = ForearmCorrections[0].Bone; Bone < LocalPose.Num(); ++Bone)
		{
			const int32 Parent = EllieParentIndices[Bone];
			if (ForearmCorrections.IsValidIndex(NextCorrection) && ForearmCorrections[NextCorrection].Bone == Bone)
			{
				const FForearmCorrection& Correction = ForearmCorrections[NextCorrection++];
				const FForearmBones& Arm = Forearms[Correction.Side];
				FTransform TargetCS;
				if (Correction.bFollowWrist)
				{
					TargetCS = EllieRefCS[Bone] * EllieRefCS[Arm.Wrist].Inverse() * WristCS[Correction.Side];
				}
				else
				{
					const FQuat FractionalTwist = FQuat::Slerp(FQuat::Identity, Twists[Correction.Side],
						Correction.TwistFraction).GetNormalized();
					TargetCS = EllieRefCS[Bone] * EllieRefCS[Arm.Elbow].Inverse()
						* FTransform(FractionalTwist) * ElbowCS[Correction.Side];
				}
				LocalPose[Bone] = TargetCS.GetRelativeTransform(GlobalPose[Parent]);
				GlobalPose[Bone] = TargetCS;
			}
			else
			{
				GlobalPose[Bone] = Parent == INDEX_NONE ? LocalPose[Bone] : LocalPose[Bone] * GlobalPose[Parent];
			}
		}
	}

	TWeakObjectPtr<const USkeletalMesh> CachedManny;
	TWeakObjectPtr<const USkeletalMesh> CachedEllie;
	TArray<FTransform> SourceMannyCS;
	TArray<FTransform> MannyRefCS;
	TArray<FTransform> EllieRefLocal;
	TArray<FTransform> EllieRefCS;
	TArray<int32> EllieParentIndices;
	TArray<int32> EllieToManny;
	TArray<FForearmCorrection> ForearmCorrections;
	FForearmBones Forearms[UE_ARRAY_COUNT(Sides)];
	TArray<FTransform> LocalPose;
	TArray<FTransform> GlobalPose;
	double LegScale = DefaultLegScale;
	int32 MannyFootL = INDEX_NONE;
	int32 MannyFootR = INDEX_NONE;
	int32 EllieAnkleL = INDEX_NONE;
	int32 EllieAnkleR = INDEX_NONE;
};

FAnimInstanceProxy* UEllieRetargetAnimInstance::CreateAnimInstanceProxy()
{
	return new FEllieRetargetAnimInstanceProxy(this);
}

void UEllieRetargetAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FEllieRetargetAnimInstanceProxy*>(InProxy);
}

void UEllieRetargetAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	UpdateDriverSnapshot();
}

void UEllieRetargetAnimInstance::NativeUninitializeAnimation()
{
	if (USkeletalMeshComponent* Target = GetOwningComponent())
	{
		if (USkeletalMeshComponent* Previous = TickPrerequisite.Get())
		{
			Target->RemoveTickPrerequisiteComponent(Previous);
		}
	}
	TickPrerequisite.Reset();
	Super::NativeUninitializeAnimation();
}

void UEllieRetargetAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	UpdateDriverSnapshot();
}

void UEllieRetargetAnimInstance::UpdateDriverSnapshot()
{
	check(IsInGameThread());
	USkeletalMeshComponent* Target = GetOwningComponent();
	if (!IsValid(DriverMesh) || DriverMesh == Target)
	{
		const ACharacter* Owner = Cast<ACharacter>(TryGetPawnOwner());
		DriverMesh = Owner && Owner->GetMesh() != Target ? Owner->GetMesh() : nullptr;
		if (!DriverMesh && Target)
		{
			DriverMesh = Cast<USkeletalMeshComponent>(Target->GetAttachParent());
		}
	}

	if (Target && TickPrerequisite.Get() != DriverMesh.Get())
	{
		if (USkeletalMeshComponent* Previous = TickPrerequisite.Get())
		{
			Target->RemoveTickPrerequisiteComponent(Previous);
		}
		if (DriverMesh)
		{
			Target->AddTickPrerequisiteComponent(DriverMesh);
		}
		TickPrerequisite = DriverMesh.Get();
	}
	if (DriverMesh)
	{
		DriverMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
	GetProxyOnGameThread<FEllieRetargetAnimInstanceProxy>().UpdateSnapshot(DriverMesh, Target);
}
