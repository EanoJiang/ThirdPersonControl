#pragma once

#include "Components/ActorComponent.h"
#include "UObject/SoftObjectPtr.h"
#include "EllieAppearanceComponent.generated.h"

class UGroomAsset;
class UGroomComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
enum class EVisibilityBasedAnimTickOption : uint8;

UCLASS(ClassGroup = (Character), meta = (BlueprintSpawnableComponent))
class THIRDPERSONCONTROL_API UEllieAppearanceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEllieAppearanceComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
	TSoftObjectPtr<USkeletalMesh> EllieBodyMeshAsset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
	TSoftObjectPtr<USkeletalMesh> EllieScrunchyMeshAsset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
	TSoftObjectPtr<UGroomAsset> EllieHairGroomAsset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
	FName HeadSocketName = TEXT("headb");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance")
	bool bEnableHairSimulation = false;

	void ForceRefreshPoseAndClearMotionVectors();

protected:
	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void OnUnregister() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UpdateAppearance();
	void ReleaseAppearance();

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<USkeletalMeshComponent> EllieBodyMesh;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<USkeletalMeshComponent> EllieScrunchyMesh;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UGroomComponent> EllieHairGroom;

	TWeakObjectPtr<USkeletalMeshComponent> HiddenDriver;
	EVisibilityBasedAnimTickOption SavedDriverTickOption;
	bool bDriverWasVisible = true;
	bool bDriverWasHiddenInGame = false;
	bool bDriverCastShadow = true;
	bool bDriverUpdatedInEditor = false;
};
