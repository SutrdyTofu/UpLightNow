// InteractableComponent.h
// F키 상호작용 대상의 공통 부모. 거리 판정과 등록만 담당하고, 실제 동작은 자식 컴포넌트가 정함.
// - UInteractNoteComponent: 글 UI 띄우기
// - UReflectBoostComponent: 다음 빛 발사 반사 강화
// UInteractNoteSubsystem이 매 프레임 가장 가까운 대상을 골라 "[F] ..." 안내를 띄우고 F 입력을 처리함

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InteractableComponent.generated.h"

UCLASS(Abstract, ClassGroup = (Interaction))
class UPLIGHTNOW_API UInteractableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInteractableComponent();

	/** 이 거리(cm) 안에 들어오면 안내가 뜸. 오브젝트 겉면(바운딩 박스)까지의 거리 기준 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact", meta = (ClampMin = "10"))
	float InteractDistance = 250.f;

	/** 화면 아래에 뜨는 안내 문구 */
	virtual FText GetPromptText() const;

	/** 오브젝트 겉면(바운딩 박스)까지의 거리 */
	float GetDistanceTo(const FVector& Point) const;

	/** 오브젝트 중심 */
	FVector GetCenter() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
