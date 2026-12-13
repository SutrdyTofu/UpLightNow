// NoBeamZone.h
// 빛 발사 금지 구역.
// - 플레이어가 이 상자 안에 있으면 빛을 쏴도 발사되지 않고, 캐릭터 위치에서 FizzleFX 파티클만 터짐 (+ FizzleSound)
// - bBlockOutsideBeams: 켜면 구역 밖에서 쏜 빛도 상자 면에서 멈춤 (구역 안으로 빛이 들어오지 못함)
// - 게임에서는 보이지 않고, 플레이어/카메라/다른 물체는 그대로 통과
// - 플레이어가 구역 안에 있는 동안 화면 위쪽 가운데에 ZoneMessage / ZoneSubMessage를 계속 띄움
// - 레벨에 "No Beam Zone"을 배치하고 Zone 상자 크기(Box Extent)나 액터 스케일로 구역을 맞춤

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NoBeamZone.generated.h"

class UBoxComponent;
class UNiagaraSystem;
class USoundBase;
class SWidget;

UCLASS(Blueprintable)
class UPLIGHTNOW_API ANoBeamZone : public AActor
{
	GENERATED_BODY()

public:
	ANoBeamZone();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	/** 금지 구역 상자 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "No Beam Zone")
	TObjectPtr<UBoxComponent> Zone;

	/** 켜면 구역 밖에서 쏜 빛도 상자 면에서 멈춤 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone")
	bool bBlockOutsideBeams = true;

	/** 구역 안에서 쏘려고 할 때 캐릭터 위치에서 터지는 파티클 (기본 NS_NoBeamFizzle) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone")
	TObjectPtr<UNiagaraSystem> FizzleFX;

	/** 구역 안에서 쏘려고 할 때 소리. 비워 두면 소리 없음 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone|Sound")
	TObjectPtr<USoundBase> FizzleSound;

	/** 구역 안에 있는 동안 화면 위에 안내 문구를 띄움 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone|Message")
	bool bShowZoneMessage = true;

	/** 안내 문구 (큰 글씨) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone|Message", meta = (MultiLine = true))
	FText ZoneMessage;

	/** 안내 문구 아래 작은 글씨 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone|Message", meta = (MultiLine = true))
	FText ZoneSubMessage;

	/** 화면 맨 위에서 문구까지 거리 (픽셀) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone|Message", meta = (ClampMin = "0"))
	float MessageTopOffset = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone|Message", meta = (ClampMin = "8"))
	int32 MessageFontSize = 30;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone|Message", meta = (ClampMin = "8"))
	int32 SubMessageFontSize = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone|Message")
	FLinearColor MessageColor = FLinearColor(1.f, 0.92f, 0.7f, 1.f);

	/** 나타나고 사라지는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "No Beam Zone|Message", meta = (ClampMin = "0.01"))
	float MessageFadeTime = 0.4f;

	/** Actor가 금지 구역 안에 있으면 그 구역을 반환 (없으면 nullptr) */
	static ANoBeamZone* FindZoneContaining(const AActor* Actor);

	/** 빛이 막힌 연출 (파티클 + 소리) */
	void PlayFizzle(const FVector& Location) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ApplyCollision();
	bool IsPlayerInside() const;
	void CreateMessageWidget();
	void RemoveMessageWidget();

	TSharedPtr<SWidget> MessageWidget;
	float MessageAlpha = 0.f;
};
