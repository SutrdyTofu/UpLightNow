// SortingPlatforms.h
// 정렬 알고리즘 기반 상승·확산 발판 기믹 액터.
// - 텍스트 숫자 없이 발판 크기(면적)만으로 순위를 표현 (가장 큰 발판 = 인덱스 0, 가장 작은 발판 = 인덱스 N-1 끝 인접)
// - 버블 / 선택 / 삽입 / 퀵 정렬 4종을 에디터에서 전환 가능
// - 플레이어가 발판에 올라타면 정렬과 동시에 초기 위치 -> 최종(상승 + 평면 확산) 슬롯 위치로 이동
// - 모든 발판이 정렬 완료 시점에 맞춰 동시에 최고 고도에 도달하도록 상승·확산 타임라인을 동기화 (옵션으로 기존 개별 이동 전환 가능)
// - 플레이어가 모든 발판에서 이탈하면 ResetDelaySeconds 후 새로운 랜덤 초기 슬롯으로 부드럽게 복귀
// - 기존 ATeleportCharacter / ABeamPortal / ABeamTraveler / APrimNavigator 및 FX 에셋 미수정

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "SortingPlatforms.generated.h"

class UArrowComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UStaticMesh;
class UStaticMeshComponent;
class USoundBase;
class UAudioComponent;

UENUM(BlueprintType)
enum class ESortAlgorithmType : uint8
{
	/** 인접한 발판끼리 비교하며 한 칸씩 교환 */
	Bubble UMETA(DisplayName = "Bubble Sort (버블 정렬)"),
	/** 매 패스마다 대상 순위 발판을 스캔해 1회 교환 (스왑 수 최소, 멀미 최소) */
	Selection UMETA(DisplayName = "Selection Sort (선택 정렬)"),
	/** 왼쪽 정렬 구간에 다음 발판을 제자리까지 밀어 넣어 삽입 */
	Insertion UMETA(DisplayName = "Insertion Sort (삽입 정렬)"),
	/** 피벗(기준) 발판을 중심으로 분할하며 교환 */
	Quick UMETA(DisplayName = "Quick Sort (퀵 정렬)")
};

UENUM(BlueprintType)
enum class ESortLayoutMode : uint8
{
	/** 인접 슬롯 간 직선 거리 + 경사각(Elevation) + 수평 각도(Yaw)로 자동 배치 */
	DistanceAndAngle UMETA(DisplayName = "Distance & Angle (거리 + 각도)"),
	/** 평면 직선 간격(cm)과 상하 높이 간격(cm)을 각각 직접 입력 */
	HorizontalAndVertical UMETA(DisplayName = "Horizontal & Vertical (평면 + 상하 간격)")
};

UENUM(BlueprintType)
enum class ESortSpreadMode : uint8
{
	/** 발판 배열의 수직 양쪽(-Y / +Y)으로 지그재그 간격을 두고 상승하다가 마지막에 직선 복귀 */
	ZigZag UMETA(DisplayName = "ZigZag (지그재그)"),
	/** 인덱스가 커질수록 뒤쪽(-Y 방향)으로 쭉 빠져 대각선 배열로 상승하다가 마지막에 직선 복귀 */
	Back   UMETA(DisplayName = "Back (뒤쪽 -Y 대각선)"),
	/** 인덱스가 커질수록 앞쪽(+Y 방향)으로 쭉 빠져 대각선 배열로 상승하다가 마지막에 직선 복귀 */
	Front  UMETA(DisplayName = "Front (앞쪽 +Y 대각선)")
};

USTRUCT(BlueprintType)
struct FSortPlatformSlotConfig
{
	GENERATED_BODY()

	/** true이면 자동 계산된 최종 최고 고도(Z) 대신 CustomMaxHeight 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot")
	bool bOverrideMaxHeight = false;

	/** 이 슬롯의 개별 최고 고도 (로컬 Z, cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot", meta = (EditCondition = "bOverrideMaxHeight", ClampMin = "0"))
	float CustomMaxHeight = 300.f;

	/** true이면 자동 계산된 초기 높이(Z) 대신 CustomStartZ 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot")
	bool bOverrideStartZ = false;

	/** 이 슬롯의 개별 초기 대기 높이 (로컬 Z, cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot", meta = (EditCondition = "bOverrideStartZ"))
	float CustomStartZ = 0.f;

	/** true이면 자동 크기(Smallest + Step) 대신 이 순위(0=가장 큼 .. N-1=가장 작음) 발판의 XY 스케일 직접 지정 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot")
	bool bOverridePlatformXYScale = false;

	/** 이 순위 발판의 XY 스케일 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot", meta = (EditCondition = "bOverridePlatformXYScale", ClampMin = "0.2"))
	float CustomPlatformXYScale = 1.0f;
};

UCLASS(Blueprintable)
class UPLIGHTNOW_API ASortingPlatforms : public AActor
{
	GENERATED_BODY()

public:
	ASortingPlatforms();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	/** 발판에 올라가지 않고도 즉시 정렬·상승을 시작 (테스트/관전용, 자동 이탈 리셋 보류) */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "SortingPlatforms|TestControls")
	void TestStartSort();

	/** 현재 상태와 무관하게 즉시 모든 발판을 새로운 랜덤 초기 슬롯으로 부드럽게 초기화 */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "SortingPlatforms|TestControls")
	void TestResetAndShuffle();

	/** 외부/블루프린트에서 일반 플레이 모드로 정렬 시작 */
	UFUNCTION(BlueprintCallable, Category = "SortingPlatforms")
	void StartSorting();

	/** 외부/블루프린트에서 즉시 랜덤 리셋 시작 */
	UFUNCTION(BlueprintCallable, Category = "SortingPlatforms")
	void StartResetToRandom();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnPlatformTriggerBeginOverlap(
		UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	// ---------- 블루프린트 연출용 이벤트 ----------
	UFUNCTION(BlueprintImplementableEvent, Category = "SortingPlatforms|Events")
	void OnSortingStarted(ESortAlgorithmType UsedAlgorithm, int32 StepCount);

	UFUNCTION(BlueprintImplementableEvent, Category = "SortingPlatforms|Events")
	void OnSortingCompleted();

	UFUNCTION(BlueprintImplementableEvent, Category = "SortingPlatforms|Events")
	void OnPlatformsReset();

protected:
	// ---------- 컴포넌트 ----------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SortingPlatforms|Components")
	TObjectPtr<USceneComponent> SceneRoot;

#if WITH_EDITORONLY_DATA
	/** 에디터 전용: 인덱스 0(큰 발판) -> 인덱스 N-1(작은 발판/끝 방향) 진행 방향 및 경사각 표시 */
	UPROPERTY(VisibleAnywhere, Category = "SortingPlatforms|Components")
	TObjectPtr<UArrowComponent> EndDirectionArrow;

	/** 에디터 전용: 정렬 완료 후 가장 상단 발판(Index N-1)이 도착할 위치·크기 와이어프레임 미리보기 */
	UPROPERTY(VisibleAnywhere, Category = "SortingPlatforms|Components")
	TObjectPtr<UBoxComponent> TopPlatformPreviewBox;

	/** 에디터 전용: 정렬 완료 후 가장 상단 발판(Index N-1) 형태 미리보기 메시 */
	UPROPERTY(VisibleAnywhere, Category = "SortingPlatforms|Components")
	TObjectPtr<UStaticMeshComponent> TopPlatformPreviewMesh;
#endif

	// ---------- 알고리즘 & 슬롯 구성 ----------
	/** 사용할 정렬 알고리즘 (버블 / 선택 / 삽입 / 퀵) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Algorithm")
	ESortAlgorithmType AlgorithmType = ESortAlgorithmType::Selection;

	/**
	 * 발판 슬롯 배열. '+' / '-' 버튼으로 발판 개수를 자유롭게 추가·삭제할 수 있습니다.
	 * - Index 0: 끝에서 가장 먼 슬롯 (정렬 후 가장 큰 발판, 최저 고도)
	 * - Index N-1: 끝과 가장 가까운 슬롯 (정렬 후 가장 작은 발판, 최고 고도)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Slots")
	TArray<FSortPlatformSlotConfig> Slots;

	// ---------- 배치 간격 및 각도 ----------
	/** 슬롯 간격 입력 방식 (거리+각도 vs 평면+상하 직접 입력) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout")
	ESortLayoutMode LayoutMode = ESortLayoutMode::DistanceAndAngle;

	/** 전체 정렬 줄의 수평 방향 각도 (로컬 Yaw, 도). 액터 회전과 별개로 대각선 방향 조정 가능 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout")
	float RowYawAngleDeg = 0.f;

	/**
	 * true이면 인접 발판들의 크기(반폭)를 자동 합산해 모서리~모서리 간격이 확보되도록 보정.
	 * (발판 크기가 커져도 MaxBeamLength로 건너뛰지 못하게 방지)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout")
	bool bIncludePlatformEdgeClearance = true;

	/** [거리+각도 모드] 초기 대기 상태의 인접 슬롯 간 직선 거리 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout", meta = (EditCondition = "LayoutMode == ESortLayoutMode::DistanceAndAngle", ClampMin = "50"))
	float StartSlotDistance = 380.f;

	/** [거리+각도 모드] 초기 대기 상태의 슬롯 배치 경사각 (도, 0이면 평평) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout", meta = (EditCondition = "LayoutMode == ESortLayoutMode::DistanceAndAngle", ClampMin = "-80", ClampMax = "80"))
	float StartElevationAngleDeg = 0.f;

	/** [거리+각도 모드] 상승·확산 완료 시 인접 슬롯 간 직선 거리 (cm). 1500 이상이면 인접 발판 간 빔 점프 차단 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout", meta = (EditCondition = "LayoutMode == ESortLayoutMode::DistanceAndAngle", ClampMin = "50"))
	float TopSlotDistance = 1750.f;

	/** [거리+각도 모드] 상승·확산 완료 시 슬롯 경사각 (도). 낮추면 평면 확산 위주, 높이면 수직 상승 위주 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout", meta = (EditCondition = "LayoutMode == ESortLayoutMode::DistanceAndAngle", ClampMin = "0", ClampMax = "85"))
	float TopElevationAngleDeg = 22.f;

	/** [평면+상하 모드] 초기 대기 상태의 슬롯 간 평면 직선 간격 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout", meta = (EditCondition = "LayoutMode == ESortLayoutMode::HorizontalAndVertical", ClampMin = "50"))
	float StartHorizontalSpacing = 380.f;

	/** [평면+상하 모드] 초기 대기 상태의 슬롯 간 상하 높이 간격 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout", meta = (EditCondition = "LayoutMode == ESortLayoutMode::HorizontalAndVertical"))
	float StartVerticalSpacing = 0.f;

	/** [평면+상하 모드] 상승·확산 완료 시 슬롯 간 평면 직선 간격 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout", meta = (EditCondition = "LayoutMode == ESortLayoutMode::HorizontalAndVertical", ClampMin = "50"))
	float TopHorizontalSpacing = 1550.f;

	/** [평면+상하 모드] 상승·확산 완료 시 슬롯 간 상하 높이 간격 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout", meta = (EditCondition = "LayoutMode == ESortLayoutMode::HorizontalAndVertical", ClampMin = "0"))
	float TopVerticalSpacing = 650.f;

	/** Index 0 슬롯(가장 낮은 슬롯)의 상승 완료 기본 최고 고도 (로컬 Z, cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Layout", meta = (ClampMin = "0"))
	float BaseTopHeight = 250.f;

	// ---------- 발판 크기 (비텍스트 순위 표현) ----------
	/** 가장 작은 발판(Rank N-1, 끝과 가장 가까운 슬롯 목표)의 XY 스케일 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Size", meta = (ClampMin = "0.3"))
	float SmallestPlatformXYScale = 0.9f;

	/** 순위가 1칸 커질수록(끝에서 멀어질수록) 발판 XY 스케일에 자동 추가되는 크기 간격 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Size", meta = (ClampMin = "0.05"))
	float PlatformScaleStep = 0.35f;

	/** 모든 발판 공통 두께 (Z 스케일) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Size", meta = (ClampMin = "0.05"))
	float PlatformThicknessZ = 0.35f;

	// ---------- 이동 / 속도 / 멀미 방지 ----------
	/** 두 발판이 자리를 바꿀 때의 이동 속도 (cm/s) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (ClampMin = "50"))
	float SwapMoveSpeed = 650.f;

	/** 스왑 1회 최소 소요 시간 (초, 인접 스왑이 너무 튀지 않도록 하한 보장) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (ClampMin = "0.1"))
	float MinSwapDuration = 0.45f;

	/** 스왑 1회 최대 소요 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (ClampMin = "0.2"))
	float MaxSwapDuration = 2.2f;

	/** 비교 대상 2개 발판을 흰색으로 하이라이트하는 대기 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (ClampMin = "0.02"))
	float CompareDelay = 0.28f;

	/** 정렬과 동시에 초기 슬롯 -> 최종(상승+확산) 슬롯으로 이동하는 속도 (cm/s). bUseFixedAscendDuration = false일 때 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (EditCondition = "!bUseFixedAscendDuration", ClampMin = "20"))
	float SlotExpandSpeed = 420.f;

	/** true이면 SlotExpandSpeed 대신 TargetAscendDuration(초)으로 상승·정렬 시간을 직접 지정합니다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion")
	bool bUseFixedAscendDuration = false;

	/** 직접 지정한 목표(또는 고정) 상승·정렬 시간 (초). 직선 합류 시간(ConvergeDuration)은 별도 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (EditCondition = "bUseFixedAscendDuration", ClampMin = "0.5"))
	float TargetAscendDuration = 12.f;

	/** true이면 모든 슬롯(0 ~ N-1)이 정렬 완료 시점에 맞춰 동시에 최고 고도에 도달하도록 상승·확산 진행도를 동기화 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion")
	bool bSyncElevationWithSortCompletion = true;

	/** true이면 목표 상승 시간(TargetAscendDuration 또는 거리 ÷ SlotExpandSpeed)에 맞춰 비교·스왑 속도를 자동 보정 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion")
	bool bMatchTargetAscendDuration = true;

	/** true이면 MinSortSpeedScale ~ MaxSortSpeedScale 범위 안에서만 속도를 보정하고, false이면 지정한 목표 시간에 정확히 맞춥니다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (EditCondition = "bMatchTargetAscendDuration"))
	bool bClampSortSpeedScale = true;

	/** 목표 상승 시간에 맞추기 위해 정렬을 느리게 할 때 허용할 최소 속도 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (EditCondition = "bMatchTargetAscendDuration && bClampSortSpeedScale", ClampMin = "0.1", ClampMax = "1.0"))
	float MinSortSpeedScale = 0.35f;

	/** 목표 상승 시간에 맞추기 위해 정렬을 빠르게 할 때 허용할 최대 속도 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (EditCondition = "bMatchTargetAscendDuration && bClampSortSpeedScale", ClampMin = "1.0", ClampMax = "6.0"))
	float MaxSortSpeedScale = 2.5f;

	/** 스왑 시 두 발판이 서로 겹치지 않게 진행 방향의 좌우(수평 직교)로 비켜 가는 최대 거리 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (ClampMin = "0"))
	float SwapSideOffset = 260.f;

	/** 상승·정렬 중 발판 배열의 수직 방향으로 벌리는 형태 (지그재그 / 뒤쪽 / 앞쪽) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion")
	ESortSpreadMode SpreadMode = ESortSpreadMode::ZigZag;

	/** 상승·정렬 중 발판 배열의 수직 방향으로 벌리는 간격 (cm). ZigZag는 좌우 폭, Back/Front는 슬롯 1칸당 뒤/앞 대각선 이동 간격. 0이면 일직선 상승 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (ClampMin = "0"))
	float PerpendicularSpread = 350.f;

	/** 정렬 시작 후 수직 간격으로 펼쳐지는 데 걸리는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (ClampMin = "0.05"))
	float SpreadOpenDuration = 0.55f;

	/** 정렬·상승 완료 후 다 같이 원래 직선 배열로 합류하는 데 걸리는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Motion", meta = (ClampMin = "0.05"))
	float ConvergeDuration = 0.75f;

	// ---------- 시작 / 리셋 ----------
	/** 게임 시작 시(BeginPlay) 발판 순서를 무작위로 섞어서 배치 (이미 정렬된 상태는 제외) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Reset")
	bool bShuffleOnBeginPlay = true;

	/** 셔플 시 최소로 보장할 스왑 횟수 (선택 정렬은 최대 N-1회로 자동 제한, 거의 정렬된 초기 상태 방지) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Reset", meta = (ClampMin = "1", ClampMax = "20"))
	int32 MinShuffleSwaps = 3;

	/** 플레이어가 발판에 처음 착지한 뒤 정렬이 시작되기까지 잠깐 대기하는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Reset", meta = (ClampMin = "0"))
	float StartDelaySeconds = 0.4f;

	/** 플레이어가 모든 발판에서 내려온 뒤 랜덤 리셋이 시작되기까지 대기 시간 N (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Reset", meta = (ClampMin = "0"))
	float ResetDelaySeconds = 3.0f;

	/** 리셋 시 새로운 랜덤 초기 슬롯으로 내려가는 속도 (cm/s) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Reset", meta = (ClampMin = "50"))
	float ResetMoveSpeed = 850.f;

	/** 리셋 최소/최대 소요 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Reset", meta = (ClampMin = "0.2"))
	float MinResetDuration = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Reset", meta = (ClampMin = "0.5"))
	float MaxResetDuration = 3.0f;

	/** true이면 정렬 도중 플레이어가 발판에서 떨어졌을 때도 ResetDelaySeconds 후 자동 리셋 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Reset")
	bool bResetIfPlayerLeavesMidSort = true;

	// ---------- 게임 내 테스트/관전 컨트롤 ----------
	/**
	 * 게임 실행 중 발판에 올라가지 않고도 정렬 과정을 확인하고 초기화할 수 있는 테스트 버튼 활성화 여부.
	 * false로 끄면 테스트 단축키 입력 및 화면 안내가 완전히 비활성화됩니다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|TestControls")
	bool bEnableInGameTestControls = false;

	/** 테스트 모드 활성화 시 정렬 시작 단축키 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|TestControls", meta = (EditCondition = "bEnableInGameTestControls"))
	FKey TestStartSortKey = EKeys::G;

	/** 테스트 모드 활성화 시 초기화(랜덤 재배치) 단축키 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|TestControls", meta = (EditCondition = "bEnableInGameTestControls"))
	FKey TestResetKey = EKeys::R;

	/** 테스트 모드 활성화 시 화면 좌상단에 상태 및 단축키 안내 표시 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|TestControls", meta = (EditCondition = "bEnableInGameTestControls"))
	bool bShowTestControlHint = true;

	// ---------- 비주얼 / 충돌 ----------
	/** 발판으로 사용할 스태틱 메시 (기본: 엔진 Cube) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	TObjectPtr<UStaticMesh> PlatformMeshAsset;

	/** 발판에 덮어쓸 머티리얼 (비워두면 메시 기본 머티리얼 유지) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	TObjectPtr<UMaterialInterface> PlatformMaterial;

	/** true이면 발판 메시 자체 머티리얼에도 상태 색상을 적용합니다. false(기본값)면 원본 머티리얼을 100% 유지합니다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	bool bTintPlatformMesh = false;

	/** true이면 발판 모양과 동일한 외곽 껍질 메시(OverlayMesh)로 비교/스왑/피벗/완료 상태를 표시합니다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	bool bUseStateOverlay = true;

	/**
	 * 발판 모양을 감싸며 상태를 표시할 머티리얼 (Fresnel 외곽선 Additive/Translucent 머티리얼 권장).
	 * 기본값은 /Game/FX/M_LightBeam이며, "Color" / "Intensity" / "PulseAlpha"(0~1) 파라미터를 자동 제어합니다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (EditCondition = "bUseStateOverlay"))
	TObjectPtr<UMaterialInterface> OverlayMaterial;

	/** true이면 Idle 및 순서에 해당하지 않는 대기 발판의 외곽 발광 메시를 완전히 숨겨 투명/원본 상태로 유지합니다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (EditCondition = "bUseStateOverlay"))
	bool bHideOverlayWhenIdle = true;

	/** 발판 원본 면과 겹치지 않도록 외곽 발광 껍질에 적용할 기본 확대 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (EditCondition = "bUseStateOverlay", ClampMin = "1.005", ClampMax = "1.25"))
	float OverlayBaseScaleMultiplier = 1.02f;

	/** 비교 중일 때 외곽 발광 껍질이 바깥으로 부풀어 오르는 최대 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (EditCondition = "bUseStateOverlay", ClampMin = "1.01", ClampMax = "1.5"))
	float CompareOverlayScaleMultiplier = 1.08f;

	/** 머티리얼 벡터 파라미터 이름 (기본: "Color") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	FName ColorParamName = TEXT("Color");

	/** 머티리얼 발광 강도 스칼라 파라미터 이름 (기본: "Intensity") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	FName IntensityParamName = TEXT("Intensity");

	/** 머티리얼 펄스/팽창 스칼라 파라미터 이름 (비교 중 0~1로 부드럽게 변함, 기본: "PulseAlpha") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	FName PulseParamName = TEXT("PulseAlpha");

	/** bHideOverlayWhenIdle = false일 때 대기 상태 오버레이 발광 세기 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (ClampMin = "0"))
	float IdleOverlayIntensity = 1.5f;

	/** 비교/스왑/피벗 활성 상태 발광 세기 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (ClampMin = "0"))
	float ActiveOverlayIntensity = 14.f;

	/** 비교 중일 때 ActiveOverlayIntensity에 곱해지는 펄스 최대 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (ClampMin = "1.0", ClampMax = "4.0"))
	float ComparePulseIntensityMultiplier = 1.6f;

	/** 정렬 완료 상태 오버레이 발광 세기 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (ClampMin = "0"))
	float CompletedOverlayIntensity = 8.f;

	/** bHideOverlayWhenIdle = false일 때 대기 색상 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	FLinearColor IdleColor = FLinearColor(0.28f, 0.34f, 0.45f, 1.f);

	/** 비교 중 색상 (흰색) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	FLinearColor CompareColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.f);

	/** 스왑 이동 중 색상 (하늘색) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	FLinearColor SwapColor = FLinearColor(0.2f, 0.78f, 1.0f, 1.f);

	/** 퀵 정렬 피벗 색상 (금색) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	FLinearColor PivotColor = FLinearColor(1.0f, 0.72f, 0.12f, 1.f);

	/** 선택 정렬 현재 최솟값 색상 (연두색) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	FLinearColor SelectionMinColor = FLinearColor(0.28f, 1.0f, 0.55f, 1.f);

	/** 정렬·이동 최종 완료 색상 (연노랑) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	FLinearColor CompletedColor = FLinearColor(1.0f, 0.92f, 0.45f, 1.f);

	/** 스왑 이동 중인 두 발판에 잔상 파티클(NS_LightTrail 등)을 표시할지 여부 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	bool bUseSwapTrail = true;

	/** 스왑 이동 중인 두 발판에 따라붙는 잔상 파티클 (기본: /Game/FX/NS_LightTrail) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (EditCondition = "bUseSwapTrail"))
	TObjectPtr<UNiagaraSystem> SwapTrailSystem;

	/** 스왑 잔상 파티클 크기 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (EditCondition = "bUseSwapTrail", ClampMin = "0.1", ClampMax = "5.0"))
	float SwapTrailScale = 1.0f;

	/** 정렬·이동 완료 시 각 발판 위에 터뜨릴 선택적 버스트 파티클 (비워두면 생략) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual")
	TObjectPtr<UNiagaraSystem> CompleteBurstSystem;

	/** 완료 버스트 파티클 크기 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Visual", meta = (ClampMin = "0.05", ClampMax = "3.0"))
	float CompleteBurstScale = 0.4f;

	// ---------- 6. 발판 움직이는 소리 (비워 두면 소리 없음) ----------
	/** 정렬 시작 / 원위치 복귀 시작 때 한 번 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Sound")
	TObjectPtr<USoundBase> MoveStartSound;

	/** 발판들이 움직이는 동안 반복 재생 (사운드 에셋에서 루프를 켜 둘 것) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Sound")
	TObjectPtr<USoundBase> MoveLoopSound;

	/** 발판 두 개가 자리를 바꿀 때마다 (교환 완료 순간) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Sound")
	TObjectPtr<USoundBase> SwapSound;

	/** 정렬 완료 / 원위치 복귀 완료로 멈출 때 한 번 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Sound")
	TObjectPtr<USoundBase> MoveStopSound;

	/** 발판 위 플레이어 감지 트리거 높이 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Collision", meta = (ClampMin = "30"))
	float TriggerHeight = 120.f;

	/** 빔 충돌 채널 (ATeleportCharacter::BeamTraceChannel과 일치, 트리거는 무시) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SortingPlatforms|Collision")
	TEnumAsByte<ECollisionChannel> BeamTraceChannel = ECC_GameTraceChannel1;

	// ---------- 에디터 배치 편의 ----------
	/**
	 * 에디터 뷰포트에서 정렬 완료 후 가장 상단 발판(Index N-1)이 도달할 위치·크기를 노란 와이어프레임 박스로 상시 표시합니다.
	 * (끝 발판과의 거리·고도를 맞출 때 유용하며, 게임 실행 시에는 자동으로 숨겨집니다.)
	 */
	UPROPERTY(EditAnywhere, Category = "SortingPlatforms|Editor")
	bool bShowTopDestinationMarker = true;

	/**
	 * true이면 가장 상단 발판 도착 위치에 실제 메시 실루엣도 함께 미리보기합니다.
	 * (게임 실행 시에는 자동으로 숨겨집니다.)
	 */
	UPROPERTY(EditAnywhere, Category = "SortingPlatforms|Editor", meta = (EditCondition = "bShowTopDestinationMarker"))
	bool bShowTopDestinationGhostMesh = false;

	/**
	 * 에디터 뷰포트에서 정렬+상승+확산이 완료된 최종 위치를 미리보기합니다.
	 * (끝 발판 위치를 맞출 때 유용하며, 게임 실행 시에는 자동으로 무시됩니다.)
	 */
	UPROPERTY(EditAnywhere, Category = "SortingPlatforms|Editor")
	bool bPreviewTopSortedState = false;

private:
	enum class ERunState : uint8
	{
		Idle,
		StartDelay,
		Sorting,
		FinishingMove,
		Converging,
		Completed,
		Resetting
	};

	enum class EStepType : uint8
	{
		Compare,
		Swap
	};

	struct FSortStep
	{
		EStepType Type = EStepType::Compare;
		int32 SlotA = INDEX_NONE;
		int32 SlotB = INDEX_NONE;
		int32 PivotSlot = INDEX_NONE;
		int32 SelectionMinSlot = INDEX_NONE;
	};

	void RebuildPlatformComponents();
	void ComputeSlotLayout();
	void BindTriggerEvents();

	float GetRankXYScale(int32 Rank) const;
	FVector GetMeshBaseExtent() const;
	FVector GetRowHorizDir() const;
	FVector GetRowSideDir() const;

	float GetSlotSpreadSignedOffset(int32 SlotIndex) const;
	float GetOpenSpreadWeightAtTime(float InMoveElapsed) const;
	float GetCurrentOpenSpreadWeight() const;
	float GetEffectiveSlotExpandSpeed() const;
	FVector GetSlotLivePositionWithDuration(int32 SlotIndex, float InMoveElapsed, float InTotalDuration, float SpreadWeight) const;
	FVector GetSlotLivePosition(int32 SlotIndex, float InMoveElapsed, float SpreadWeight) const;
	bool AreAllSlotsAtTop(float InMoveElapsed) const;

	void SetPlatformLocalPosition(int32 PlatformIndex, const FVector& LocalPos);
	void UpdateOverlayMeshTransform(int32 PlatformIndex, float ScaleMulXY, float ScaleMulZ);
	void ApplyPlatformVisualState(int32 PlatformIndex, bool bActiveState, const FLinearColor& Color, float Intensity, float PulseAlpha = 0.f);
	void ResetAllVisualStatesToIdle();
	void ApplyCompletedVisualStates();
	void SetPlatformTrailActive(int32 PlatformIndex, bool bActive);
	void DeactivateAllSwapTrails();

	void ShufflePlatformSlots(TArray<int32>& OutSlotToPlatform) const;
	void EnsurePlayerTickOrder();
	void BuildSortSteps();
	void BuildSortStepsForOrder(const TArray<int32>& Order, TArray<FSortStep>& OutSteps) const;
	void BuildBubbleSteps(TArray<int32>& Sim, TArray<FSortStep>& OutSteps) const;
	void BuildSelectionSteps(TArray<int32>& Sim, TArray<FSortStep>& OutSteps) const;
	void BuildInsertionSteps(TArray<int32>& Sim, TArray<FSortStep>& OutSteps) const;
	void BuildQuickSteps(TArray<int32>& Sim, int32 Low, int32 High, TArray<FSortStep>& OutSteps) const;
	float SimulateSortTimeline(float CandidateTotalDuration, float SpeedScale, TArray<float>& OutStepDurations) const;
	void PrepareSortSchedule();

	void BeginSortingInternal(bool bFromTestControl);
	void BeginResetInternal();
	void EnterConvergingOrFinish();
	void FinishSortingAndExpansion();

	void TickSorting(float DeltaTime);
	void TickFinishingMove(float DeltaTime);
	void TickConverging(float DeltaTime);
	void TickResetting(float DeltaTime);
	void TickInGameTestControls();

	bool IsPlayerOnAnyPlatform() const;
	FString GetStateDisplayName() const;
	FString GetAlgorithmDisplayName() const;

private:
	/** 동적으로 생성된 발판 메시 (Index == Rank: 0=가장 큼 .. N-1=가장 작음) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PlatformMeshes;

	/** 발판 모양을 그대로 감싸 상태 발광을 표시하는 전용 외곽 껍질 메시 (충돌 없음, Nanite 비활성) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PlatformOverlayMeshes;

	/** 동적으로 생성된 발판 상단 플레이어 감지 트리거 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> PlatformTriggers;

	/** 동적 머티리얼 인스턴스 (PlatformMeshes와 1:1) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PlatformMIDs;

	/** 발판별 외곽 발광 껍질 Dynamic Material 인스턴스 (PlatformOverlayMeshes와 1:1) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PlatformOverlayMIDs;

	/** 발판별 스왑 잔상 나이아가라 컴포넌트 (NS_LightTrail) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> PlatformTrailComps;

	/** 각 슬롯 s의 초기 대기 로컬 위치 */
	TArray<FVector> SlotStartPositions;

	/** 각 슬롯 s의 최종(상승+확산) 로컬 위치 */
	TArray<FVector> SlotTopPositions;

	/** 각 슬롯 s의 Start -> Top 이동 총 거리 */
	TArray<float> SlotTotalMoveDists;

	/** 모든 슬롯 중 가장 먼 Start -> Top 이동 거리 */
	float MaxSlotMoveDist = 0.f;

	/** 현재 각 슬롯 s에 배치된 발판 인덱스(=Rank). 정렬 완료 시 [0, 1, ..., N-1] */
	TArray<int32> SlotToPlatform;

	/** 현재 발판 p의 마지막 로컬 위치 (리셋 시작점 보간용) */
	TArray<FVector> PlatformCurrentPositions;

	/** 발판별 외곽 발광 껍질 현재 확대 배율 캐시 */
	TArray<float> PlatformOverlayScaleMuls;

	// 정렬 스텝 및 상태 머신
	ERunState State = ERunState::Idle;
	TArray<FSortStep> SortSteps;
	TArray<float> PlannedStepDurations;
	float TotalSortDuration = 0.f;
	float ActiveSortSpeedScale = 1.f;
	int32 CurrentStepIndex = 0;
	float StepElapsed = 0.f;
	float CurrentSwapDuration = 0.5f;
	bool bSwapStepInitialized = false;

	float StartDelayElapsed = 0.f;
	float MoveElapsed = 0.f;
	float ConvergeElapsed = 0.f;
	float ConvergeStartSpreadWeight = 1.f;
	float PlayerLeftElapsed = 0.f;
	bool bStartedByTestControl = false;

	// 리셋 보간 상태
	TArray<int32> ResetTargetSlotToPlatform;
	TArray<FVector> ResetStartPositions;
	TArray<FVector> ResetEndPositions;
	float ResetElapsed = 0.f;
	float ResetDuration = 1.2f;

	/** 발판이 항상 캐릭터보다 먼저 틱되도록 선행 틱을 등록한 플레이어 폰 */
	TWeakObjectPtr<APawn> RegisteredTickPlayer;

	// 사운드
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MoveAudio;

	void BeginMoveSound();
	void EndMoveSound();
};
