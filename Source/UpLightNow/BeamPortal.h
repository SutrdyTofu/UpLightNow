// BeamPortal.h
// 빛줄기 전용 포탈. 빛줄기가 닿으면 짝 포탈로 이동한 뒤 가던 방향 그대로 계속 진행합니다.
// - 양방향: A의 짝을 B로 지정하면 B의 짝도 자동으로 A가 됨 (포탈은 1:1 짝끼리만 연결)
// - 캐릭터는 포탈에 닿아도 이동하지 않음 (빔 채널만 막고 나머지 채널은 전부 무시)
// - 짝이 없는 포탈은 빛줄기를 막는 벽처럼 동작
// - 포탈 면은 액터의 로컬 X축(화살표 방향)을 바라봄. 앞/뒤 어느 쪽으로 들어와도 동작

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BeamPortal.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UArrowComponent;

UCLASS()
class UPLIGHTNOW_API ABeamPortal : public AActor
{
	GENERATED_BODY()

public:
	ABeamPortal();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Destroyed() override;

#if WITH_EDITOR
	virtual void PreEditChange(FProperty* PropertyAboutToChange) override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void PostEditImport() override;
#endif

	UFUNCTION(BlueprintPure, Category = "Portal")
	ABeamPortal* GetLinkedPortal() const { return LinkedPortal; }

	/** 짝 포탈 지정. 상대 포탈의 짝도 자동으로 이 포탈이 됨. nullptr이면 연결 해제 */
	UFUNCTION(BlueprintCallable, Category = "Portal")
	void SetLinkedPortal(ABeamPortal* NewLinked);

	/** 이 포탈에 닿은 지점을 짝 포탈 면 위의 같은 위치로 변환 (짝이 없으면 그대로 반환) */
	FVector TransformPointToLinked(const FVector& WorldPoint) const;

	/** 이 포탈로 들어온 빛줄기 방향을 짝 포탈에서 나갈 방향으로 변환 (짝이 없으면 그대로 반환) */
	FVector TransformDirectionToLinked(const FVector& WorldDir) const;

protected:
	/** 빔 채널만 Block, 나머지는 Ignore로 설정 */
	void ApplyBeamCollision();

protected:
	// ---------- 컴포넌트 ----------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<USceneComponent> SceneRoot;

	/** 빛줄기 판정용 얇은 박스. 크기를 바꾸면 PortalMesh도 같이 맞춰 주세요 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UBoxComponent> BeamCollision;

	/** 보이기만 하는 메시 (콜리전 없음). 블루프린트에서 메시/머티리얼 교체 가능 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> PortalMesh;

#if WITH_EDITORONLY_DATA
	/** 에디터 전용: 포탈 면이 바라보는 방향(로컬 X축) 표시 */
	UPROPERTY(VisibleAnywhere, Category = "Portal")
	TObjectPtr<UArrowComponent> FacingArrow;
#endif

	// ---------- 연결 ----------
	/** 짝 포탈. 레벨에 배치된 다른 BeamPortal을 지정하면 양쪽이 자동으로 서로 연결됨 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<ABeamPortal> LinkedPortal;

	/**
	 * false: 들어온 방향을 월드 기준 그대로 유지 (기본값, "가던 방향 그대로")
	 * true: 포탈 방향 기준으로 회전 (포탈 게임 방식. 입구로 들어가면 출구 앞면으로 나옴)
	 * 빛줄기가 "들어간" 포탈의 설정이 적용됨
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Portal")
	bool bRotateWithPortal = false;

	/** 빔 충돌 채널. ATeleportCharacter::BeamTraceChannel과 같아야 함 (보통 GameTraceChannel1) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Portal")
	TEnumAsByte<ECollisionChannel> BeamTraceChannel = ECC_GameTraceChannel1;

private:
	/** 에디터에서 짝을 바꿀 때 이전 짝을 기억해 두었다가 연결을 정리하기 위한 값 */
	TWeakObjectPtr<ABeamPortal> PreviousLinkedPortal;
};
