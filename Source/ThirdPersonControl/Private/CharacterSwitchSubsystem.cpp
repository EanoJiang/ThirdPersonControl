#include "CharacterSwitchSubsystem.h"

#include "BaseController.h"
#include "Components/SkeletalMeshComponent.h"
#include "EllieAppearanceComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "SCharacterSwitchWheel.h"

#define LOCTEXT_NAMESPACE "CharacterSwitch"

namespace
{
	constexpr double HoldThresholdSeconds = 0.22;
}

bool UCharacterSwitchSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UCharacterSwitchSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FCharacterSwitchOption& Hero = Options.AddDefaulted_GetRef();
	Hero.Id = TEXT("Hero");
	Hero.DisplayName = LOCTEXT("HeroName", "英雄 Hero");
	Hero.Subtitle = LOCTEXT("HeroSubtitle", "Manny · 原始控制");
	Hero.AccentColor = FLinearColor(0.30f, 0.78f, 1.0f, 1.0f);
	Hero.CharacterClass = TSoftClassPtr<ABaseController>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/BP_Hero.BP_Hero_C")));

	FCharacterSwitchOption& Ellie = Options.AddDefaulted_GetRef();
	Ellie.Id = TEXT("Ellie");
	Ellie.DisplayName = LOCTEXT("EllieName", "艾莉 Ellie");
	Ellie.Subtitle = LOCTEXT("EllieSubtitle", "TLOU2 · Hero控制");
	Ellie.AccentColor = FLinearColor(0.96f, 0.64f, 0.30f, 1.0f);
	Ellie.CharacterClass = TSoftClassPtr<ABaseController>(FSoftObjectPath(TEXT("/Game/Characters/Ellie/BP_Hero_Ellie.BP_Hero_Ellie_C")));
}

void UCharacterSwitchSubsystem::Deinitialize()
{
	CloseWheel(false);
	Super::Deinitialize();
}

void UCharacterSwitchSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!IsWheelOpen())
	{
		return;
	}
	APlayerController* PC = WheelController.Get();
	if (!PC || !WheelViewport.IsValid())
	{
		CloseWheel(false);
		return;
	}
	const double Now = FPlatformTime::Seconds();
	Wheel->TickUnscaled(static_cast<float>(FMath::Clamp(Now - LastRealTick, 0.0001, 0.1)));
	LastRealTick = Now;
	if (bTabHeld && bObservedPhysicalTabDown && !bTapToggleMode && !PC->IsInputKeyDown(EKeys::Tab))
	{
		OnSwitchKeyReleased(PC);
	}
}

TStatId UCharacterSwitchSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCharacterSwitchSubsystem, STATGROUP_Tickables);
}

void UCharacterSwitchSubsystem::OnSwitchKeyPressed(APlayerController* PC)
{
	if (IsWheelOpen())
	{
		if (PC && PC == WheelController.Get() && bTapToggleMode)
		{
			CloseWheel(true);
		}
		return;
	}

	const double PressTime = FPlatformTime::Seconds();
	OpenWheel(PC);
	if (IsWheelOpen())
	{
		bTabHeld = true;
		bObservedPhysicalTabDown = PC && PC->IsInputKeyDown(EKeys::Tab);
		bTapToggleMode = false;
		TabPressTime = PressTime;
		Wheel->SetTapToggleMode(false);
	}
}

void UCharacterSwitchSubsystem::OnSwitchKeyReleased(APlayerController* PC)
{
	if (!IsWheelOpen() || !PC || PC != WheelController.Get() || !bTabHeld)
	{
		return;
	}
	bTabHeld = false;
	if (bSelectionChanged || FPlatformTime::Seconds() - TabPressTime >= HoldThresholdSeconds)
	{
		CloseWheel(true);
		return;
	}

	bTapToggleMode = true;
	Wheel->SetTapToggleMode(true);
}

void UCharacterSwitchSubsystem::OpenWheel(APlayerController* PC)
{
	if (IsWheelOpen() || bSwitchingCharacter || !IsValid(PC) || PC->GetWorld() != GetWorld()
		|| !PC->IsLocalController() || !PC->HasAuthority() || !Cast<ABaseController>(PC->GetPawn()) || Options.IsEmpty())
	{
		return;
	}
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport || !Viewport->GetGameViewport())
	{
		return;
	}

	WheelController = PC;
	WheelViewport = Viewport;
	const int32 ActiveIndex = FindActiveCharacterIndex(PC);
	HighlightedIndex = Options.IsValidIndex(ActiveIndex) ? ActiveIndex : 0;
	bSelectionChanged = false;
	bTabHeld = false;
	bTapToggleMode = true;
	LastRealTick = FPlatformTime::Seconds();

	const TWeakObjectPtr<UCharacterSwitchSubsystem> WeakThis(this);
	Wheel = SNew(SCharacterSwitchWheel)
		.Options(Options)
		.ActiveIndex(ActiveIndex)
		.HighlightedIndex(HighlightedIndex)
		.TimeDilation(WheelTimeDilation)
		.OnHighlightChanged([WeakThis](int32 Index)
		{
			if (UCharacterSwitchSubsystem* Self = WeakThis.Get())
			{
				Self->SetHighlightedIndex(Index);
			}
		})
		.OnConfirmSelection([WeakThis](int32 Index)
		{
			if (UCharacterSwitchSubsystem* Self = WeakThis.Get())
			{
				Self->SetHighlightedIndex(Index);
				Self->CloseWheel(true);
			}
		})
		.OnCancel([WeakThis]()
		{
			if (UCharacterSwitchSubsystem* Self = WeakThis.Get())
			{
				Self->CloseWheel(false);
			}
		})
		.OnSwitchKeyReleased([WeakThis]()
		{
			if (UCharacterSwitchSubsystem* Self = WeakThis.Get())
			{
				Self->OnSwitchKeyReleased(Self->WheelController.Get());
			}
		});

	SavedTimeDilation = GetWorld()->GetWorldSettings()->TimeDilation;
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), WheelTimeDilation);
	bSavedShowMouseCursor = PC->bShowMouseCursor;
	PC->SetIgnoreLookInput(true);
	PC->SetIgnoreMoveInput(true);
	PC->bShowMouseCursor = true;

	Viewport->AddViewportWidgetContent(Wheel.ToSharedRef(), 100);
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(Wheel);
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	PC->SetInputMode(InputMode);

	int32 Width = 0;
	int32 Height = 0;
	PC->GetViewportSize(Width, Height);
	if (Width > 0 && Height > 0)
	{
		PC->SetMouseLocation(Width / 2, Height / 2);
	}
}

void UCharacterSwitchSubsystem::CloseWheel(bool bConfirmSwitch)
{
	if (!IsWheelOpen())
	{
		return;
	}

	const int32 Selected = HighlightedIndex;
	const TWeakObjectPtr<APlayerController> PC = WheelController;
	const TWeakObjectPtr<UGameViewportClient> Viewport = WheelViewport;
	const TSharedPtr<SCharacterSwitchWheel> ClosingWheel = MoveTemp(Wheel);
	WheelController.Reset();
	WheelViewport.Reset();
	HighlightedIndex = INDEX_NONE;
	bTabHeld = false;
	bObservedPhysicalTabDown = false;
	bTapToggleMode = false;

	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), SavedTimeDilation);
	if (APlayerController* Controller = PC.Get())
	{
		Controller->SetIgnoreLookInput(false);
		Controller->SetIgnoreMoveInput(false);
		Controller->bShowMouseCursor = bSavedShowMouseCursor;
	}
	if (Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(ClosingWheel.ToSharedRef());
		if (APlayerController* Controller = PC.Get())
		{
			Controller->SetInputMode(FInputModeGameOnly());
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().SetAllUserFocusToGameViewport();
			}
		}
	}
	if (bConfirmSwitch && PC.IsValid())
	{
		SwitchCharacter(PC.Get(), Selected);
	}
}

bool UCharacterSwitchSubsystem::IsWheelOpen() const
{
	return Wheel.IsValid();
}

int32 UCharacterSwitchSubsystem::GetActiveCharacterIndex() const
{
	return FindActiveCharacterIndex(IsWheelOpen() ? WheelController.Get() : GetWorld()->GetFirstPlayerController());
}

int32 UCharacterSwitchSubsystem::FindActiveCharacterIndex(const APlayerController* PC) const
{
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return INDEX_NONE;
	}
	for (const UClass* PawnClass = Pawn->GetClass(); PawnClass; PawnClass = PawnClass->GetSuperClass())
	{
		const FSoftObjectPath ClassPath(PawnClass);
		const int32 Index = Options.IndexOfByPredicate([&ClassPath](const FCharacterSwitchOption& Option)
		{
			return Option.CharacterClass.ToSoftObjectPath() == ClassPath;
		});
		if (Index != INDEX_NONE)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

int32 UCharacterSwitchSubsystem::GetHighlightedIndex() const
{
	return HighlightedIndex;
}

void UCharacterSwitchSubsystem::SetHighlightedIndex(int32 NewIndex)
{
	if (IsWheelOpen() && Options.IsValidIndex(NewIndex) && NewIndex != HighlightedIndex)
	{
		HighlightedIndex = NewIndex;
		bSelectionChanged = true;
		Wheel->SetHighlightedIndex(NewIndex);
	}
}

bool UCharacterSwitchSubsystem::SwitchToCharacterIndex(int32 OptionIndex)
{
	APlayerController* PC = IsWheelOpen() ? WheelController.Get() : GetWorld()->GetFirstPlayerController();
	const bool bSwitched = SwitchCharacter(PC, OptionIndex);
	if (bSwitched && IsWheelOpen() && WheelController.Get() == PC)
	{
		Wheel->SetActiveIndex(OptionIndex);
	}
	return bSwitched;
}

bool UCharacterSwitchSubsystem::SwitchCharacter(APlayerController* PC, int32 OptionIndex)
{
	if (bSwitchingCharacter || !Options.IsValidIndex(OptionIndex) || !IsValid(PC) || !PC->HasAuthority())
	{
		return false;
	}
	ABaseController* OldChar = Cast<ABaseController>(PC->GetPawn());
	if (!IsValid(OldChar))
	{
		return false;
	}

	TGuardValue<bool> SwitchGuard(bSwitchingCharacter, true);
	const FCharacterSwitchOption& Option = Options[OptionIndex];
	UClass* CharacterClass = Option.CharacterClass.LoadSynchronous();
	if (!CharacterClass || CharacterClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogTemp, Warning, TEXT("Character switch could not load a spawnable class for %s (%s)."),
			*Option.Id.ToString(), *Option.CharacterClass.ToString());
		return false;
	}
	if (OldChar->GetClass() == CharacterClass)
	{
		return true;
	}

	const FVector Location = OldChar->GetActorLocation();
	const FRotator ActorRotation = OldChar->GetActorRotation();
	const FRotator ControlRotation = PC->GetControlRotation();
	const UCharacterMovementComponent* OldMovement = OldChar->GetCharacterMovement();
	const FVector Velocity = OldMovement->Velocity;
	const EMovementMode MovementMode = OldMovement->MovementMode;
	const uint8 CustomMovementMode = OldMovement->CustomMovementMode;
	const EGroundGait GroundGait = OldChar->CurrentGroundGait;
	const ERotationMode RotationMode = OldChar->CurrentRotationMode;
	const bool bIsGamepadInput = OldChar->bIsGamepadInput;
	const bool bShouldAim = OldChar->bShouldAim;
	const bool bIsSwitchToRotating = OldChar->bIsSwitchToRotating;
	const bool bHadCollision = OldChar->GetActorEnableCollision();

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	OldChar->SetActorEnableCollision(false);
	ABaseController* NewChar = GetWorld()->SpawnActor<ABaseController>(CharacterClass, Location, ActorRotation, SpawnParameters);
	if (!IsValid(NewChar) || !IsValid(PC) || !IsValid(OldChar) || PC->GetPawn() != OldChar)
	{
		if (IsValid(NewChar))
		{
			NewChar->Destroy();
		}
		if (IsValid(OldChar))
		{
			OldChar->SetActorEnableCollision(bHadCollision);
		}
		return false;
	}

	NewChar->SetGroundGait(GroundGait);
	NewChar->SetRotationMode(RotationMode);
	NewChar->bIsGamepadInput = bIsGamepadInput;
	NewChar->bShouldAim = bShouldAim;
	NewChar->bIsSwitchToRotating = bIsSwitchToRotating;

	PC->Possess(NewChar);
	if (!IsValid(PC) || !IsValid(NewChar) || PC->GetPawn() != NewChar)
	{
		if (IsValid(NewChar))
		{
			NewChar->Destroy();
		}
		if (IsValid(OldChar))
		{
			OldChar->SetActorEnableCollision(bHadCollision);
			if (IsValid(PC) && !PC->GetPawn())
			{
				PC->Possess(OldChar);
				PC->SetControlRotation(ControlRotation);
			}
		}
		return false;
	}
	UCharacterMovementComponent* NewMovement = NewChar->GetCharacterMovement();
	NewMovement->SetMovementMode(MovementMode, CustomMovementMode);
	NewMovement->Velocity = Velocity;
	NewMovement->UpdateComponentVelocity();
	PC->SetControlRotation(ControlRotation);
	PC->SetViewTarget(NewChar);

	if (UEllieAppearanceComponent* Appearance = NewChar->FindComponentByClass<UEllieAppearanceComponent>())
	{
		Appearance->ForceRefreshPoseAndClearMotionVectors();
	}
	else if (USkeletalMeshComponent* Mesh = NewChar->GetMesh())
	{
		Mesh->TickAnimation(0.0f, false);
		Mesh->RefreshBoneTransforms();
	}
	if (IsValid(OldChar))
	{
		OldChar->Destroy();
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
