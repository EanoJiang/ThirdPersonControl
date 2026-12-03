#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CharacterSwitchSubsystem.generated.h"

class ABaseController;
class APlayerController;
class SCharacterSwitchWheel;
class UGameViewportClient;

USTRUCT(BlueprintType)
struct THIRDPERSONCONTROL_API FCharacterSwitchOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterSwitch")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterSwitch")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterSwitch")
	FText Subtitle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterSwitch")
	FLinearColor AccentColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterSwitch")
	TSoftClassPtr<ABaseController> CharacterClass;
};

UCLASS()
class THIRDPERSONCONTROL_API UCharacterSwitchSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CharacterSwitch")
	float WheelTimeDilation = 0.1f;

	UFUNCTION(BlueprintCallable, Category = "CharacterSwitch")
	void OnSwitchKeyPressed(APlayerController* PC);

	UFUNCTION(BlueprintCallable, Category = "CharacterSwitch")
	void OnSwitchKeyReleased(APlayerController* PC);

	UFUNCTION(BlueprintCallable, Category = "CharacterSwitch")
	void OpenWheel(APlayerController* PC);

	UFUNCTION(BlueprintCallable, Category = "CharacterSwitch")
	void CloseWheel(bool bConfirmSwitch);

	UFUNCTION(BlueprintCallable, Category = "CharacterSwitch")
	bool SwitchToCharacterIndex(int32 OptionIndex);

	UFUNCTION(BlueprintCallable, Category = "CharacterSwitch")
	bool IsWheelOpen() const;

	UFUNCTION(BlueprintCallable, Category = "CharacterSwitch")
	int32 GetActiveCharacterIndex() const;

	UFUNCTION(BlueprintCallable, Category = "CharacterSwitch")
	int32 GetHighlightedIndex() const;

	UFUNCTION(BlueprintCallable, Category = "CharacterSwitch")
	void SetHighlightedIndex(int32 NewIndex);

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	bool SwitchCharacter(APlayerController* PC, int32 OptionIndex);
	int32 FindActiveCharacterIndex(const APlayerController* PC) const;

	UPROPERTY(Transient)
	TArray<FCharacterSwitchOption> Options;

	TSharedPtr<SCharacterSwitchWheel> Wheel;
	TWeakObjectPtr<APlayerController> WheelController;
	TWeakObjectPtr<UGameViewportClient> WheelViewport;
	int32 HighlightedIndex = INDEX_NONE;
	float SavedTimeDilation = 1.0f;
	double LastRealTick = 0.0;
	double TabPressTime = 0.0;
	bool bTabHeld = false;
	bool bObservedPhysicalTabDown = false;
	bool bTapToggleMode = false;
	bool bSelectionChanged = false;
	bool bSavedShowMouseCursor = false;
	bool bSwitchingCharacter = false;
};
