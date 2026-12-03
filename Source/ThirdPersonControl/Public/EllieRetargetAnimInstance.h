#pragma once

#include "Animation/AnimInstance.h"
#include "EllieRetargetAnimInstance.generated.h"

class USkeletalMeshComponent;

UCLASS()
class THIRDPERSONCONTROL_API UEllieRetargetAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Retarget")
	TObjectPtr<USkeletalMeshComponent> DriverMesh;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUninitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	void UpdateDriverSnapshot();

	TWeakObjectPtr<USkeletalMeshComponent> TickPrerequisite;
};
