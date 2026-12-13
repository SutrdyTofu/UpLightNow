// LightBlockSequencer.h
// "빛이 블럭이 되는" 순차 생성 기믹.
// - TriggerActor(예: Dark_Stone_Block_6)를 플레이어가 밟으면 Blocks 배열 순서대로 블럭이 하나씩 나타남
// - 간격: FirstInterval(1.5초)에서 매번 IntervalMultiplier(0.7 = 30%씩 감소)를 곱하다가 MinInterval(0.1초)에서 멈춤
// - 나타날 때: 블럭 크기의 직사각형 흰 빛 파티클(AppearFX, 무중력) + 블럭 메시가 흰 빛으로 빛나다가 돌로 굳는 연출(GlowOverlayMaterial)
// - 게임 시작 시 Blocks는 숨김 + 충돌 없음 (bHideBlocksAtStart)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LightBlockSequencer.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraSystem;
class USoundBase;

UCLASS(Blueprintable)
class UPLIGHTNOW_API ALightBlockSequencer : public AActor
{
	GENERATED_BODY()

public:
	ALightBlockSequencer();

	virtual void Tick(float DeltaTime) override;

	/** 순서대로 나타날 블럭들 (배열 순서 = 나타나는 순서) */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Light Blocks")
	TArray<TObjectPtr<AActor>> Blocks;

	/** 플레이어가 이 액터 위에 올라서면 시작 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Light Blocks")
	TObjectPtr<AActor> TriggerActor;

	/** 게임 시작 시 블럭들을 숨기고 충돌을 끔 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks")
	bool bHideBlocksAtStart = true;

	/** 밟은 뒤 첫 블럭이 나타나기까지 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Timing", meta = (ClampMin = "0"))
	float StartDelay = 0.f;

	/** 첫 블럭 -> 둘째 블럭 간격 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Timing", meta = (ClampMin = "0.01"))
	float FirstInterval = 1.5f;

	/** 블럭마다 간격에 곱하는 값 (0.7 = 30%씩 줄어듦) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Timing", meta = (ClampMin = "0.01", ClampMax = "1"))
	float IntervalMultiplier = 0.7f;

	/** 간격 최소값 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Timing", meta = (ClampMin = "0.01"))
	float MinInterval = 0.1f;

	/** 블럭이 나타날 때 블럭 중심에서 터지는 파티클 (기본 NS_LightBlockForm: 블럭 크기 직사각형, 흰색, 무중력) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Look")
	TObjectPtr<UNiagaraSystem> AppearFX;

	/** 파티클이 블럭보다 이만큼 먼저 나옴 (초). 0 = 동시에 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Look", meta = (ClampMin = "0"))
	float ParticleLeadTime = 0.3f;

	/** 블럭 메시 위에 덮는 빛 머티리얼 (기본 M_LightToBlock). Fade 1 -> FinalGlow 로 줄어듦 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Look")
	TObjectPtr<UMaterialInterface> GlowOverlayMaterial;

	/** 흰 빛에서 돌로 굳는 데 걸리는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Look", meta = (ClampMin = "0.05"))
	float GlowDuration = 1.2f;

	/** 빛 밝기 (머티리얼 Intensity) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Look", meta = (ClampMin = "0"))
	float GlowIntensity = 8.f;

	/** 다 굳은 뒤에도 남길 은은한 빛 (0 = 완전히 돌, 0.1 = 살짝 빛남) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Look", meta = (ClampMin = "0", ClampMax = "1"))
	float FinalGlow = 0.f;

	/** 나타날 때 이 크기에서 원래 크기로 커짐 (1 = 크기 변화 없음) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Look", meta = (ClampMin = "0.1", ClampMax = "1"))
	float StartScale = 0.85f;

	/** 블럭이 나타날 때 소리 (블럭 위치). 비워 두면 소리 없음 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks|Sound")
	TObjectPtr<USoundBase> AppearSound;

	/** 다 나타난 뒤 플레이어가 마지막 블럭을 밟으면 플레이 타이머(엔딩 기록)를 멈춤 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light Blocks")
	bool bStopRunTimerOnLastBlock = true;

	/** 시작 (보통 TriggerActor를 밟으면 자동 호출) */
	UFUNCTION(BlueprintCallable, Category = "Light Blocks")
	void StartSequence();

	/** 블럭이 하나 나타날 때 / 모두 나타났을 때 (연출용) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Light Blocks")
	void OnBlockAppeared(AActor* Block, int32 Index);

	UFUNCTION(BlueprintImplementableEvent, Category = "Light Blocks")
	void OnSequenceFinished();

protected:
	virtual void BeginPlay() override;

private:
	bool IsPlayerOnTrigger() const;
	bool IsPlayerOn(const AActor* Actor) const;
	void SpawnAppearFX(int32 Index);
	void RevealBlock(int32 Index);
	void UpdateGlows(float DeltaTime);

	bool bStarted = false;
	bool bFinished = false;
	bool bTimerStopped = false;
	int32 NextIndex = 0;
	float Timer = 0.f;
	float CurrentInterval = 2.f;

	// 빛나는 중인 블럭들
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> GlowMIDs;

	// 파티클은 나왔고 블럭은 아직 안 나온 것들 (Index, 남은 시간)
	TArray<TPair<int32, float>> PendingReveals;

	TArray<TWeakObjectPtr<AActor>> GlowBlocks;
	TArray<float> GlowElapsed;
	TArray<FVector> GlowBaseScale;
};
