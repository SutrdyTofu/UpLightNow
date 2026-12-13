// PrimNavigator.h
// 과잉 친절 프림(Prim) 네비게이션 발판 액터.
// - 플레이어가 빛나는 발판을 밟거나(걷기/순간이동 착지) 범위에 진입하면 발동
// - 시작점~끝점 범위 안의 발판 및 장식품 오브젝트를 정점으로 수집
// - 프림(Prim) MST 탐색 과정을 흰색 빛줄기로 단계별 시각화한 뒤, 시작→끝 경로만 연노랑으로 강조
// - 기존 ATeleportCharacter / ABeamPortal / ABeamTraveler 및 FX 에셋을 수정하지 않는 독립 액터

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PrimNavigator.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;

UENUM(BlueprintType)
enum class EPrimCompletionMode : uint8
{
	/** 끝점 노드가 트리에 연결되는 순간 프림 탐색을 종료하고 경로 강조 */
	StopAtEnd UMETA(DisplayName = "Stop At End (끝점 도달 시 종료)"),
	/** 수집된 모든 오브젝트를 끝까지 MST로 연결한 뒤 시작→끝 경로 강조 */
	ExploreAll UMETA(DisplayName = "Explore All (전체 연결 후 경로 강조)")
};

UENUM(BlueprintType)
enum class EPrimSideBranchMode : uint8
{
	/** 시작→끝 경로 외 곁가지 선들을 흐린 흰색으로 유지 */
	KeepDimmed UMETA(DisplayName = "Keep Dimmed (흐린 흰색 유지)"),
	/** 시작→끝 경로 외 곁가지 선들도 밝은 흰색으로 유지 */
	KeepFull UMETA(DisplayName = "Keep Full (밝은 흰색 유지)"),
	/** 완료 후 시작→끝 경로 외 곁가지 선들을 서서히 제거 */
	FadeOut UMETA(DisplayName = "Fade Out (서서히 제거)")
};

UENUM(BlueprintType)
enum class EPrimPathVanishMode : uint8
{
	/** 유지 시간 후 즉시 숨김 */
	Instant UMETA(DisplayName = "Instant (즉시 숨김)"),
	/** 순서대로 한 마디씩 약하게 터지며 소멸 */
	SequentialPop UMETA(DisplayName = "Sequential Pop (순차 약한 폭발)"),
	/** 경로 전체가 동시에 약하게 터지며 소멸 */
	SimultaneousPop UMETA(DisplayName = "Simultaneous Pop (동시 약한 폭발)")
};

UENUM(BlueprintType)
enum class EPrimPathVanishOrder : uint8
{
	/** 시작점 → 끝점 정순 (발판 앞 시야부터 열림) */
	StartToEnd UMETA(DisplayName = "Start To End (시작 → 끝)"),
	/** 끝점 → 시작점 역순 (발판 쪽으로 말려 들어옴) */
	EndToStart UMETA(DisplayName = "End To Start (끝 → 시작)")
};

UCLASS(Blueprintable)
class UPLIGHTNOW_API APrimNavigator : public AActor
{
	GENERATED_BODY()

public:
	APrimNavigator();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	/** 수동 또는 블루프린트에서도 네비게이션 실행 가능 */
	UFUNCTION(BlueprintCallable, Category = "PrimNavigator")
	void StartNavigation();

	/** 현재 표시 중인 모든 빛줄기와 상태 초기화 */
	UFUNCTION(BlueprintCallable, Category = "PrimNavigator")
	void ClearNavigation();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnTriggerBeginOverlap(
		UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	// ---------- 블루프린트 연출용 이벤트 ----------
	UFUNCTION(BlueprintImplementableEvent, Category = "PrimNavigator|Events")
	void OnNavigationStarted(int32 CollectedNodeCount);

	UFUNCTION(BlueprintImplementableEvent, Category = "PrimNavigator|Events")
	void OnNavigationCompleted(int32 TotalEdgeCount, int32 FinalPathEdgeCount);

protected:
	// ---------- 컴포넌트 ----------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimNavigator|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	/** 플레이어가 밟고 올라설 시작 발판 메시 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimNavigator|Components")
	TObjectPtr<UStaticMeshComponent> PadMesh;

	/** 걷기/순간이동 진입 감지용 트리거 (BeamTraceChannel은 무시) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimNavigator|Components")
	TObjectPtr<UBoxComponent> TriggerVolume;

	/** 발동 전 "밟아보세요" 유도를 위해 발판 위에 둥둥 떠서 깜빡이는 빛 구체 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimNavigator|Components")
	TObjectPtr<UStaticMeshComponent> IdleOrbMesh;

	/** 유도용 포인트 라이트 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimNavigator|Components")
	TObjectPtr<UPointLightComponent> IdleGlow;

	/** 선택적 3D 안내 문구 (똥겜 감성 표지판) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimNavigator|Components")
	TObjectPtr<UTextRenderComponent> PromptText;

	/** 탐색 진행 중 선 끝을 따라다니는 소형 빛 구체 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimNavigator|Components")
	TObjectPtr<UStaticMeshComponent> ScannerOrbMesh;

	/** 탐색 스캐너에 붙는 선택적 꼬리 파티클 (예: NS_LightTrail) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PrimNavigator|Components")
	TObjectPtr<UNiagaraComponent> ScannerTrail;

	// ---------- 목적지 설정 ----------
	/** 끝점 타겟 액터. 지정하면 EndPointOffset 대신 이 액터 위치를 끝점으로 사용 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "PrimNavigator|Target")
	TObjectPtr<AActor> TargetEndActor;

	/** TargetEndActor가 비어 있을 때 사용하는 로컬 끝점 위치 (뷰포트에서 위젯 드래그 가능) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Target", meta = (MakeEditWidget = true))
	FVector EndPointOffset = FVector(1200.f, 0.f, 0.f);

	/** 시작점 빛줄기가 뻗어나갈 발판 위 Z 오프셋 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Target")
	float StartNodeZOffset = 25.f;

	// ---------- 정점 수집 필터 ----------
	/** 시작점~끝점 바운딩 박스에서 사방으로 더 넓혀 수집할 여유 범위 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection", meta = (ClampMin = "0"))
	FVector SearchPadding = FVector(400.f, 400.f, 400.f);

	/** 이 크기(반경/반축)보다 작은 초소형 액터는 정점에서 제외 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection", meta = (ClampMin = "0"))
	float MinNodeExtent = 10.f;

	/** 이 크기(반축)보다 큰 거대 배경/바다/건물은 정점에서 제외 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection", meta = (ClampMin = "10"))
	float MaxNodeExtent = 400.f;

	/** 너무 붙어 있는 중복 정점을 합치기 위한 최소 거리 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection", meta = (ClampMin = "0"))
	float MinNodeSpacing = 60.f;

	/** 수집할 최대 정점 개수 (시작/끝 포함) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection", meta = (ClampMin = "2", ClampMax = "200"))
	int32 MaxCollectedNodes = 64;

	/** 수집한 오브젝트 바운딩 상단에서 얼마나 위로 띄워 선을 이을지 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection")
	float NodeTopZOffset = 12.f;

	/** 이 태그가 붙은 액터는 정점 수집에서 제외 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection")
	FName IgnoreTag = TEXT("IgnoreNav");

	/** 비어 있지 않으면 이 태그가 붙은 액터만 수집 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection")
	FName RequiredTag = NAME_None;

	/** true면 시작점→끝점 방향 기준으로 시작 발판 뒤쪽에 있는 오브젝트는 제외 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection")
	bool bExcludeBehindStart = true;

	/** true면 시작 발판 바로 아래에서 발판을 받치고 있는 바닥/플랫폼 메시는 제외 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Collection")
	bool bExcludeFloorUnderPad = true;

	// ---------- 프림 알고리즘 & 진행 연출 ----------
	/** 프림 탐색 종료 방식 (에디터 드롭다운에서 선택) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm")
	EPrimCompletionMode CompletionMode = EPrimCompletionMode::ExploreAll;

	/** 완료 후 시작→끝 경로를 제외한 곁가지 선 처리 방식 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm")
	EPrimSideBranchMode SideBranchMode = EPrimSideBranchMode::KeepDimmed;

	/** 다음 간선을 뻗기까지의 간격 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "0.01"))
	float StepInterval = 0.14f;

	/** 간선 하나가 시작점에서 다음 점까지 자라나는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "0.0"))
	float BeamGrowDuration = 0.09f;

	/** 최종 경로의 간선들이 연노랑으로 차례로 물드는 간격 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "0.01"))
	float HighlightStepInterval = 0.06f;

	/** 최종 경로가 흰색→연노랑으로 물드는 색상 보간 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "0.05"))
	float ColorTransitionDuration = 0.25f;

	/** 최종 경로 하이라이트 완료 후 남은 곁가지가 페이드아웃(또는 흐려지기) 시작할 때까지의 대기 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "0.0"))
	float SideBranchFadeDelay = 0.0f;

	/** 남은 곁가지가 페이드아웃(또는 흐려짐) 되는 데 걸리는 시간 (초, 0이면 즉시 처리) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "0.0"))
	float SideBranchFadeDuration = 0.25f;

	/** 흰색 가지가 모두 사라진 뒤 연노랑 경로만 단독으로 유지하는 시간 (초, 0이면 사라지지 않고 유지) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "0.0"))
	float PathHoldDuration = 2.5f;

	/** 유지 시간이 끝난 뒤 연노랑 경로가 사라지는 방식 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm")
	EPrimPathVanishMode PathVanishMode = EPrimPathVanishMode::SequentialPop;

	/** 순차 소멸(SequentialPop) 시 사라지는 순서 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm")
	EPrimPathVanishOrder PathVanishOrder = EPrimPathVanishOrder::StartToEnd;

	/** 순차 소멸 시 다음 간선으로 넘어가는 간격 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "0.01"))
	float PathVanishStepInterval = 0.06f;

	/** 연노랑 간선 하나가 부풀었다가 터지며 사라지는 데 걸리는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "0.0"))
	float PathVanishDuration = 0.24f;

	/** 소멸 직전 선 굵기가 순간적으로 부푸는 배수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "1.0"))
	float PathVanishExpandMultiplier = 1.35f;

	/** 소멸 직전 선 발광이 순간적으로 밝아지는 배수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Algorithm", meta = (ClampMin = "1.0"))
	float PathVanishFlashMultiplier = 1.4f;

	// ---------- 빛줄기 및 발판 비주얼 ----------
	/** 빛줄기 반지름 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look", meta = (ClampMin = "0.5"))
	float BeamRadius = 4.f;

	/** 최종 경로 완성 시 빛줄기 반지름 배수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look", meta = (ClampMin = "1.0"))
	float PathBeamRadiusMultiplier = 1.6f;

	/** 탐색 중 선 색상 (흰색) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look")
	FLinearColor SearchingColor = FLinearColor(1.f, 1.f, 1.f);

	/** 곁가지 유지 시 흐려진 선 색상 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look")
	FLinearColor DimmedBranchColor = FLinearColor(0.32f, 0.32f, 0.35f);

	/** 경로 완성 시 최종 경로 색상 (연노랑) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look")
	FLinearColor PathFoundColor = FLinearColor(1.f, 0.95f, 0.55f);

	/** 탐색 중 선 발광 배수 (Unlit Emissive 머티리얼 연결 시 블룸 제어용) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look", meta = (ClampMin = "0.1"))
	float SearchingEmissiveIntensity = 2.5f;

	/** 최종 경로 선 발광 배수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look", meta = (ClampMin = "0.1"))
	float PathEmissiveIntensity = 5.0f;

	/** 빛줄기 머티리얼. 비우면 엔진 기본 도형 머티리얼 사용 (Unlit+Emissive 머티리얼 권장) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look")
	TObjectPtr<UMaterialInterface> BeamMaterial;

	/** 발판 머티리얼. 비우면 엔진 기본 도형 머티리얼 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look")
	TObjectPtr<UMaterialInterface> PadMaterial;

	/** 머티리얼 벡터 파라미터 이름 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look")
	FName ColorParamName = TEXT("Color");

	/** 빔 충돌 채널 (트리거가 이 채널을 무시하도록 유지, 기본 GameTraceChannel1) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "PrimNavigator|Trigger")
	TEnumAsByte<ECollisionChannel> BeamTraceChannel = ECC_GameTraceChannel1;

	/** 발판 위 3D 안내 문구 표시 여부 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Look")
	bool bShowPromptText = true;

	// ---------- 선택적 기존 VFX (수정 없이 재생만) ----------
	/** 발판을 밟아 탐색을 시작할 때 터뜨릴 파티클 (예: NS_LightBurst) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|FX")
	TObjectPtr<UNiagaraSystem> TriggerBurstFX;

	/** 최종 경로를 찾았을 때 끝점에 터뜨릴 파티클 (예: NS_LightBurst) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|FX")
	TObjectPtr<UNiagaraSystem> FinishBurstFX;

	/** 탐색 선 끝점을 따라가는 스캐너 구체에 붙일 꼬리 파티클 (예: NS_LightTrail) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|FX")
	TObjectPtr<UNiagaraSystem> ScannerTrailFX;

	/** 유지 시간 종료 후 연노랑 경로가 사라질 때 각 노드 위치에 약하게 터뜨릴 파티클 (예: NS_LightBurst) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|FX")
	TObjectPtr<UNiagaraSystem> PathVanishBurstFX;

	/** 연노랑 경로 소멸 폭발 파티클 크기 배수 (약하게 터지도록 작게 설정) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|FX", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float PathVanishBurstScale = 0.4f;

	// ---------- 발동 & 디버그 ----------
	/** true면 한 번만 발동, false면 쿨타임 후 재발동 가능 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Trigger")
	bool bOneShot = false;

	/** 재발동 가능 시 완료/소멸 후 다시 밟을 수 있을 때까지의 대기 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Trigger", meta = (ClampMin = "0"))
	float RetriggerCooldown = 2.0f;

	/** true면 ACharacter만 발동, false면 모든 Pawn 발동 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Trigger")
	bool bTriggerOnlyPlayerCharacter = true;

	/** 에디터 뷰포트에서 선택/이동 시 수집 범위와 정점 프리뷰를 잠시 표시 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PrimNavigator|Debug")
	bool bPreviewNodesInEditor = false;

private:
	enum class ENavState : uint8
	{
		Idle,
		Searching,
		Highlighting,
		WaitingSideBranchFade,
		FadingSideBranches,
		HoldingPath,
		VanishingPath,
		Completed
	};

	struct FBeamVisual
	{
		TObjectPtr<UStaticMeshComponent> Mesh = nullptr;
		TObjectPtr<UMaterialInstanceDynamic> MID = nullptr;
		FVector Start = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		float GrowElapsed = 0.f;
		bool bOnFinalPath = false;
		bool bHighlightTriggered = false;
		bool bSideBranchFadeFinished = false;
		bool bVanishTriggered = false;
		bool bVanishBurstSpawned = false;
		float ColorBlendElapsed = 0.f;
		float VanishElapsed = 0.f;
		float CurrentRadiusScale = 1.f;
	};

	struct FPrimEdgeStep
	{
		int32 FromNode = INDEX_NONE;
		int32 ToNode = INDEX_NONE;
		bool bOnFinalPath = false;
	};

	void CollectNavigationNodes(TArray<FVector>& OutNodes, int32& OutEndNodeIndex) const;
	FVector GetStartWorldPosition() const;
	FVector GetEndWorldPosition() const;
	void BuildPrimSteps(const TArray<FVector>& Nodes, int32 EndNodeIndex);

	void AdvanceSearchStep();
	void AdvanceHighlightStep();
	void BeginSideBranchPhase();
	void BeginSideBranchFade();
	void BeginHoldingOrComplete();
	void BeginVanishPhase();
	void AdvanceVanishStep();
	void UpdateBeams(float DeltaTime);
	void UpdateIdleVisuals(float DeltaTime);

	FBeamVisual& AcquireBeamVisual(int32 Index);
	void ApplyBeamTransform(UStaticMeshComponent* Mesh, const FVector& A, const FVector& B, float Radius) const;
	void ApplyBeamColor(FBeamVisual& Beam, const FLinearColor& Color, float EmissiveMultiplier) const;
	void ApplySideBranchFade(FBeamVisual& Beam, float Alpha) const;
	void SpawnOneShotFX(UNiagaraSystem* System, const FVector& Location, float Scale = 1.f) const;
	void ResetIdleOrbAppearance(bool bVisible);

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CachedCylinderMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PadMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> IdleOrbMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ScannerOrbMID;

	TArray<FBeamVisual> BeamPool;
	int32 ActiveBeamCount = 0;

	TArray<FVector> CachedNodes;
	TArray<FPrimEdgeStep> PlannedSteps;
	TArray<int32> FinalPathStepIndices;

	ENavState NavState = ENavState::Idle;
	int32 NextSearchStepIndex = 0;
	int32 NextHighlightOrderIndex = 0;
	int32 NextVanishOrderIndex = 0;
	float StepTimer = 0.f;
	float HighlightTimer = 0.f;
	float PhaseTimer = 0.f;
	float VanishTimer = 0.f;
	float IdlePulseTime = 0.f;
	bool bHasActivatedOnce = false;
	double LastCompletedTime = -1000.0;
};
