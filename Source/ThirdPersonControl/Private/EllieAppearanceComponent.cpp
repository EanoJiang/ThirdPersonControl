#include "EllieAppearanceComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EllieRetargetAnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/Character.h"
#include "GroomAsset.h"
#include "GroomComponent.h"
#include "ReferenceSkeleton.h"

namespace
{
	FTransform ComputeBoneRefCS(const USkeletalMesh& Mesh, FName SocketName)
	{
		const USkeletalMeshSocket* Socket = Mesh.FindSocket(SocketName);
		const FReferenceSkeleton& Skeleton = Mesh.GetRefSkeleton();
		const TArray<FTransform>& RefLocal = Skeleton.GetRefBonePose();
		FTransform RefCS = Socket ? Socket->GetSocketLocalTransform() : FTransform::Identity;
		for (int32 Bone = Skeleton.FindBoneIndex(Socket ? Socket->BoneName : SocketName);
			Bone != INDEX_NONE; Bone = Skeleton.GetParentIndex(Bone))
		{
			RefCS = RefCS * RefLocal[Bone];
		}
		return RefCS;
	}

	void AttachAppearanceMesh(UPrimitiveComponent& Component, USceneComponent* Parent, FName Socket, const FTransform& Transform)
	{
		if (Component.GetAttachParent() != Parent || Component.GetAttachSocketName() != Socket)
		{
			if (Component.IsRegistered())
			{
				Component.AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform, Socket);
			}
			else
			{
				Component.SetupAttachment(Parent, Socket);
			}
		}
		Component.SetRelativeTransform(Transform);
		Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component.SetBoundsScale(3.0f);
	}

	template <typename T>
	void DestroyAppearanceMesh(TObjectPtr<T>& Component)
	{
		if (IsValid(Component))
		{
			Component->DestroyComponent();
		}
		Component = nullptr;
	}
}

UEllieAppearanceComponent::UEllieAppearanceComponent()
	: EllieBodyMeshAsset(FSoftObjectPath(TEXT("/Game/GuitarPractice/MetaHuman/SK_Ellie_Seattle_GroomReady.SK_Ellie_Seattle_GroomReady")))
	, EllieScrunchyMeshAsset(FSoftObjectPath(TEXT("/Game/GuitarPractice/MetaHuman/SK_Ellie_Hair_Scrunchy.SK_Ellie_Hair_Scrunchy")))
	, EllieHairGroomAsset(FSoftObjectPath(TEXT("/Game/GuitarPractice/MetaHuman/Groom/Groom_Ellie_Hair.Groom_Ellie_Hair")))
	, SavedDriverTickOption(EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones)
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UEllieAppearanceComponent::OnRegister()
{
	Super::OnRegister();
	UpdateAppearance();
}

void UEllieAppearanceComponent::BeginPlay()
{
	Super::BeginPlay();
	UpdateAppearance();
}

void UEllieAppearanceComponent::OnUnregister()
{
	ReleaseAppearance();
	Super::OnUnregister();
}

void UEllieAppearanceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseAppearance();
	Super::EndPlay(EndPlayReason);
}

void UEllieAppearanceComponent::UpdateAppearance()
{
	ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (IsTemplate() || !IsValid(Owner) || Owner->IsTemplate() || !GetWorld())
	{
		return;
	}
	USkeletalMeshComponent* Driver = Owner->GetMesh();
	USceneComponent* Parent = Owner->GetCapsuleComponent();
	if (!Parent)
	{
		Parent = Owner->GetRootComponent();
	}
	USkeletalMesh* BodyAsset = EllieBodyMeshAsset.LoadSynchronous();
	if (!Driver || !Parent || !BodyAsset)
	{
		ReleaseAppearance();
		return;
	}

	if (HiddenDriver.Get() != Driver)
	{
		ReleaseAppearance();
		HiddenDriver = Driver;
		bDriverWasVisible = Driver->GetVisibleFlag();
		bDriverWasHiddenInGame = Driver->bHiddenInGame;
		bDriverCastShadow = Driver->CastShadow;
		bDriverUpdatedInEditor = Driver->GetUpdateAnimationInEditor();
		SavedDriverTickOption = Driver->VisibilityBasedAnimTickOption;
	}
	Driver->SetVisibility(false, false);
	Driver->SetHiddenInGame(true, false);
	Driver->SetCastShadow(false);
	Driver->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	if (!Driver->GetUpdateAnimationInEditor())
	{
		Driver->SetUpdateAnimationInEditor(true);
	}

	constexpr EObjectFlags ComponentFlags = RF_Transient | RF_DuplicateTransient;
	if (!IsValid(EllieBodyMesh))
	{
		EllieBodyMesh = NewObject<USkeletalMeshComponent>(Owner, NAME_None, ComponentFlags);
		EllieBodyMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		EllieBodyMesh->SetUpdateAnimationInEditor(true);
	}
	AttachAppearanceMesh(*EllieBodyMesh, Parent, NAME_None, Driver->GetRelativeTransform());
	if (EllieBodyMesh->GetSkeletalMeshAsset() != BodyAsset)
	{
		EllieBodyMesh->SetSkeletalMesh(BodyAsset);
	}
	if (EllieBodyMesh->GetAnimClass() != UEllieRetargetAnimInstance::StaticClass())
	{
		EllieBodyMesh->SetAnimInstanceClass(UEllieRetargetAnimInstance::StaticClass());
	}
	EllieBodyMesh->AddTickPrerequisiteComponent(Driver);
	if (!EllieBodyMesh->IsRegistered())
	{
		EllieBodyMesh->RegisterComponent();
	}

	const FTransform HeadRefInv = ComputeBoneRefCS(*BodyAsset, HeadSocketName).Inverse();
	if (USkeletalMesh* ScrunchyAsset = EllieScrunchyMeshAsset.LoadSynchronous())
	{
		if (!IsValid(EllieScrunchyMesh))
		{
			EllieScrunchyMesh = NewObject<USkeletalMeshComponent>(Owner, NAME_None, ComponentFlags);
		}
		AttachAppearanceMesh(*EllieScrunchyMesh, EllieBodyMesh, HeadSocketName, HeadRefInv);
		if (EllieScrunchyMesh->GetSkeletalMeshAsset() != ScrunchyAsset)
		{
			EllieScrunchyMesh->SetSkeletalMesh(ScrunchyAsset);
		}
		if (!EllieScrunchyMesh->IsRegistered())
		{
			EllieScrunchyMesh->RegisterComponent();
		}
	}
	else
	{
		DestroyAppearanceMesh(EllieScrunchyMesh);
	}

	if (UGroomAsset* HairAsset = EllieHairGroomAsset.LoadSynchronous())
	{
		if (!IsValid(EllieHairGroom))
		{
			EllieHairGroom = NewObject<UGroomComponent>(Owner, NAME_None, ComponentFlags);
		}
		AttachAppearanceMesh(*EllieHairGroom, EllieBodyMesh, HeadSocketName, HeadRefInv);
		EllieHairGroom->SimulationSettings.bOverrideSettings = true;
		if (EllieHairGroom->GroomAsset != HairAsset)
		{
			EllieHairGroom->SetGroomAsset(HairAsset, nullptr, false);
		}
		EllieHairGroom->SetEnableSimulation(bEnableHairSimulation);
		if (!EllieHairGroom->IsRegistered())
		{
			EllieHairGroom->RegisterComponent();
		}
	}
	else
	{
		DestroyAppearanceMesh(EllieHairGroom);
	}
}

void UEllieAppearanceComponent::ReleaseAppearance()
{
	DestroyAppearanceMesh(EllieHairGroom);
	DestroyAppearanceMesh(EllieScrunchyMesh);
	DestroyAppearanceMesh(EllieBodyMesh);
	if (USkeletalMeshComponent* Driver = HiddenDriver.Get())
	{
		Driver->SetVisibility(bDriverWasVisible, false);
		Driver->SetHiddenInGame(bDriverWasHiddenInGame, false);
		Driver->SetCastShadow(bDriverCastShadow);
		Driver->VisibilityBasedAnimTickOption = SavedDriverTickOption;
		if (Driver->GetUpdateAnimationInEditor() != bDriverUpdatedInEditor)
		{
			Driver->SetUpdateAnimationInEditor(bDriverUpdatedInEditor);
		}
	}
	HiddenDriver.Reset();
}

void UEllieAppearanceComponent::ForceRefreshPoseAndClearMotionVectors()
{
	const ACharacter* Owner = Cast<ACharacter>(GetOwner());
	if (USkeletalMeshComponent* Driver = Owner ? Owner->GetMesh() : nullptr)
	{
		Driver->TickAnimation(0.0f, false);
		Driver->RefreshBoneTransforms();
	}
	if (IsValid(EllieBodyMesh))
	{
		EllieBodyMesh->TickAnimation(0.0f, false);
		EllieBodyMesh->RefreshBoneTransforms();
		EllieBodyMesh->ClearMotionVector();
		EllieBodyMesh->MarkRenderStateDirty();
	}
	if (IsValid(EllieScrunchyMesh))
	{
		EllieScrunchyMesh->RefreshBoneTransforms();
		EllieScrunchyMesh->ClearMotionVector();
		EllieScrunchyMesh->MarkRenderStateDirty();
	}
}
