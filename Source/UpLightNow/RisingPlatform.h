// RisingPlatform.h
// 플레이어가 밟으면 올라가는 발판.
// - 발판 윗면의 감지 박스에 플레이어가 올라서면 StartDelay 후 RiseHeight만큼 RiseDuration 동안 부드럽게 상승
// - bReturnWhenEmpty: 플레이어가 내린 뒤 ReturnDelay가 지나면 원래 높이로 복귀 (복귀 중 다시 밟으면 다시 상승)
// - 레벨에 "Rising Platform"을 배치하고 디테일 패널에서 메시/크기/높이/시간을 조절. 블루프린트로 상속해 연출 이벤트 사용 가능

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RisingPlatform.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class USoundBase;
class UAudioComponent;

UCLASS(Blueprintable)
class UPLIGHTNOW_API ARisingPlatform : public AActor
{
	GENERATED_BODY()

public:
	ARisingPlatform();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rising Platform")
	TObjectPtr<USceneComponent> SceneRoot;

	/** 실제로 움직이는 발판. 메시와 크기(스케일)는 이 컴포넌트에서 바꾸면 됨 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rising Platform")
	TObjectPtr<UStaticMeshComponent> Platform;

	/** 발판 윗면에 올라섰는지 감지하는 박스 (크기는 발판 메시에 맞춰 자동 설정) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rising Platform")
	TObjectPtr<UBoxComponent> StepTrigger;

	/** 올라가는 높이 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform")
	float RiseHeight = 300.f;

	/** 올라가는 데 걸리는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform", meta = (ClampMin = "0.05"))
	float RiseDuration = 2.f;

	/** 밟고 나서 올라가기 시작할 때까지 대기 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform", meta = (ClampMin = "0"))
	float StartDelay = 0.2f;

	/** 플레이어가 내리면 원래 높이로 돌아갈지 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform")
	bool bReturnWhenEmpty = true;

	/** 내린 뒤 돌아가기 시작할 때까지 대기 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform", meta = (ClampMin = "0", EditCondition = "bReturnWhenEmpty"))
	float ReturnDelay = 1.5f;

	/** 내려가는 데 걸리는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform", meta = (ClampMin = "0.05", EditCondition = "bReturnWhenEmpty"))
	float ReturnDuration = 2.f;

	/** 플레이어만 반응 (끄면 AI 등 모든 폰이 밟아도 올라감) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform")
	bool bPlayerOnly = true;

	// ---------- 6. 발판 움직이는 소리 (비워 두면 소리 없음) ----------
	/** 올라가기/내려가기 시작할 때 한 번 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform|Sound")
	TObjectPtr<USoundBase> MoveStartSound;

	/** 움직이는 동안 발판에 붙어서 반복 재생 (사운드 에셋에서 루프를 켜 둘 것) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform|Sound")
	TObjectPtr<USoundBase> MoveLoopSound;

	/** 꼭대기/바닥에 도착해서 멈출 때 한 번 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rising Platform|Sound")
	TObjectPtr<USoundBase> MoveStopSound;

	/** 블루프린트 연출용 이벤트 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Rising Platform")
	void OnStartRising();

	UFUNCTION(BlueprintImplementableEvent, Category = "Rising Platform")
	void OnReachedTop();

	UFUNCTION(BlueprintImplementableEvent, Category = "Rising Platform")
	void OnStartReturning();

	UFUNCTION(BlueprintImplementableEvent, Category = "Rising Platform")
	void OnReachedBottom();

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnTriggerBegin(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnTriggerEnd(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	bool IsRider(const AActor* Actor) const;
	void BeginMoveSound();
	void EndMoveSound();

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MoveAudio;

	void UpdateTriggerShape();
	void ApplyAlpha();

	enum class EPlatformState : uint8
	{
		Bottom,
		WaitingToRise,
		Rising,
		Top,
		WaitingToReturn,
		Returning
	};

	EPlatformState State = EPlatformState::Bottom;
	float Alpha = 0.f;   // 0 = 원래 높이, 1 = 꼭대기
	float Timer = 0.f;
	int32 RiderCount = 0;
	FVector PlatformBaseLocation = FVector::ZeroVector;
	FVector TriggerOffset = FVector::ZeroVector;
};
