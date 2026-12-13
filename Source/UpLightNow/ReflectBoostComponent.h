// ReflectBoostComponent.h
// 상호작용(F)하면 플레이어의 "다음 빛 발사 한 번"을 반사 강화 상태로 만드는 컴포넌트.
// - 반사 강화: 반사 횟수 제한 없음(ATeleportCharacter::BoostMaxReflections, 기본 100번까지),
//   거울에 반사될 때마다 최대 충전 길이(MaxBeamLength)만큼 다시 진행
// - 빛을 한 번 쏘면(이동에 성공하면) 효과가 사라짐. 다시 상호작용하면 다시 얻음

#pragma once

#include "CoreMinimal.h"
#include "InteractableComponent.h"
#include "ReflectBoostComponent.generated.h"

class APlayerController;
class UNiagaraSystem;
class USoundBase;

UCLASS(ClassGroup = (Interaction), meta = (BlueprintSpawnableComponent, DisplayName = "Reflect Boost"))
class UPLIGHTNOW_API UReflectBoostComponent : public UInteractableComponent
{
	GENERATED_BODY()

public:
	UReflectBoostComponent();

	virtual FText GetPromptText() const override;

	/** 켜면 한 번 사용 후 오브젝트가 사라짐 (일회용 아이템) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reflect Boost")
	bool bConsumeOnUse = false;

	/** 상호작용 순간 오브젝트 중심에서 터지는 파티클 (기본 NS_BookBurst). 비우면 파티클 없음 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reflect Boost")
	TObjectPtr<UNiagaraSystem> UseFX;

	/** 7. 반사 강화를 얻는 순간 소리 (오브젝트 위치). 비워 두면 소리 없음 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reflect Boost|Sound")
	TObjectPtr<USoundBase> BoostSound;

	/** 플레이어에게 반사 강화 부여. 성공하면 true */
	bool Apply(APlayerController* PC);
};
