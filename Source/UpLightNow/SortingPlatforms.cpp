// SortingPlatforms.cpp

#include "SortingPlatforms.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
	const FName TagSortPlatformMesh(TEXT("SortPlatformMesh"));
	const FName TagSortOverlayMesh(TEXT("SortPlatformOverlay"));
	const FName TagSortPlatformTrigger(TEXT("SortPlatformTrigger"));
	const FName TagSortPlatformRim(TEXT("SortPlatformRim"));
	const FName TagSortPlatformTrail(TEXT("SortPlatformTrail"));
	const FName TagSortCompareBeam(TEXT("SortCompareBeam"));
}

ASortingPlatforms::ASortingPlatforms()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		PlatformMeshAsset = CubeFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LightBeamMatFinder(TEXT("/Game/FX/M_LightBeam.M_LightBeam"));
	if (LightBeamMatFinder.Succeeded())
	{
		OverlayMaterial = LightBeamMatFinder.Object;
	}
	else
	{
		static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (BasicMatFinder.Succeeded())
		{
			OverlayMaterial = BasicMatFinder.Object;
		}
	}

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> TrailFinder(TEXT("/Game/FX/NS_LightTrail.NS_LightTrail"));
	if (TrailFinder.Succeeded())
	{
		SwapTrailSystem = TrailFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> BurstFinder(TEXT("/Game/FX/NS_LightBurst.NS_LightBurst"));
	if (BurstFinder.Succeeded())
	{
		CompleteBurstSystem = BurstFinder.Object;
	}

#if WITH_EDITORONLY_DATA
	EndDirectionArrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("EndDirectionArrow"));
	if (EndDirectionArrow)
	{
		EndDirectionArrow->SetupAttachment(SceneRoot);
		EndDirectionArrow->ArrowSize = 2.5f;
		EndDirectionArrow->ArrowColor = FColor(255, 230, 110);
		EndDirectionArrow->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
	}

	TopPlatformPreviewBox = CreateEditorOnlyDefaultSubobject<UBoxComponent>(TEXT("TopPlatformPreviewBox"));
	if (TopPlatformPreviewBox)
	{
		TopPlatformPreviewBox->SetupAttachment(SceneRoot);
		TopPlatformPreviewBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TopPlatformPreviewBox->SetCollisionResponseToAllChannels(ECR_Ignore);
		TopPlatformPreviewBox->SetGenerateOverlapEvents(false);
		TopPlatformPreviewBox->SetHiddenInGame(true);
		TopPlatformPreviewBox->ShapeColor = FColor(255, 220, 50);
		TopPlatformPreviewBox->SetLineThickness(3.5f);
	}

	TopPlatformPreviewMesh = CreateEditorOnlyDefaultSubobject<UStaticMeshComponent>(TEXT("TopPlatformPreviewMesh"));
	if (TopPlatformPreviewMesh)
	{
		TopPlatformPreviewMesh->SetupAttachment(SceneRoot);
		TopPlatformPreviewMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TopPlatformPreviewMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		TopPlatformPreviewMesh->SetGenerateOverlapEvents(false);
		TopPlatformPreviewMesh->SetCastShadow(false);
		TopPlatformPreviewMesh->SetHiddenInGame(true);
	}
#endif

	// 기본 5개 슬롯 생성 (에디터에서 '+' / '-'로 자유 증감 가능)
	Slots.SetNum(5);
}

void ASortingPlatforms::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

#if WITH_EDITORONLY_DATA
	if (EndDirectionArrow)
	{
		const float PreviewPitch = (LayoutMode == ESortLayoutMode::DistanceAndAngle)
			? TopElevationAngleDeg
			: FMath::RadiansToDegrees(FMath::Atan2(TopVerticalSpacing, FMath::Max(TopHorizontalSpacing, 1.f)));
		EndDirectionArrow->SetRelativeRotation(FRotator(PreviewPitch, RowYawAngleDeg, 0.f));
	}
#endif

	RebuildPlatformComponents();
	ComputeSlotLayout();

	const int32 NumPlatforms = Slots.Num();

#if WITH_EDITORONLY_DATA
	const bool bShowMarker = bShowTopDestinationMarker && !bPreviewTopSortedState && NumPlatforms > 0;
	if (TopPlatformPreviewBox)
	{
		TopPlatformPreviewBox->SetVisibility(bShowMarker);
		if (bShowMarker && SlotTopPositions.IsValidIndex(NumPlatforms - 1))
		{
			const float TopScale = GetRankXYScale(NumPlatforms - 1);
			const FVector Scale3D(TopScale, TopScale, PlatformThicknessZ);
			const FBox LocalBox = PlatformMeshAsset
				? PlatformMeshAsset->GetBoundingBox()
				: FBox(FVector(-50.f), FVector(50.f));

			const FVector LocalCenter = LocalBox.GetCenter() * Scale3D;
			const FVector RotatedCenter = FRotator(0.f, RowYawAngleDeg, 0.f).RotateVector(LocalCenter);
			const FVector BoxExtent = LocalBox.GetExtent() * Scale3D + FVector(2.f);

			TopPlatformPreviewBox->SetRelativeLocation(SlotTopPositions[NumPlatforms - 1] + RotatedCenter);
			TopPlatformPreviewBox->SetRelativeRotation(FRotator(0.f, RowYawAngleDeg, 0.f));
			TopPlatformPreviewBox->SetBoxExtent(BoxExtent, false);
		}
	}

	if (TopPlatformPreviewMesh)
	{
		const bool bShowGhost = bShowMarker && bShowTopDestinationGhostMesh;
		TopPlatformPreviewMesh->SetVisibility(bShowGhost);
		if (bShowGhost && SlotTopPositions.IsValidIndex(NumPlatforms - 1))
		{
			const float TopScale = GetRankXYScale(NumPlatforms - 1);
			if (PlatformMeshAsset && TopPlatformPreviewMesh->GetStaticMesh() != PlatformMeshAsset)
			{
				TopPlatformPreviewMesh->SetStaticMesh(PlatformMeshAsset);
			}
			if (PlatformMaterial)
			{
				TopPlatformPreviewMesh->SetMaterial(0, PlatformMaterial);
			}
			TopPlatformPreviewMesh->SetRelativeLocation(SlotTopPositions[NumPlatforms - 1]);
			TopPlatformPreviewMesh->SetRelativeRotation(FRotator(0.f, RowYawAngleDeg, 0.f));
			TopPlatformPreviewMesh->SetRelativeScale3D(FVector(TopScale, TopScale, PlatformThicknessZ));
		}
	}
#endif

	if (NumPlatforms <= 0)
	{
		return;
	}

	// 에디터 뷰포트에서는 정렬 상태 미리보기 지원 (PIE/게임 월드에서는 BeginPlay가 랜덤 배치)
	const bool bIsGameWorld = GetWorld() && GetWorld()->IsGameWorld();
	if (!bIsGameWorld)
	{
		SlotToPlatform.SetNum(NumPlatforms);
		PlatformCurrentPositions.SetNum(NumPlatforms);

		for (int32 i = 0; i < NumPlatforms; ++i)
		{
			SlotToPlatform[i] = i;
			const FVector PreviewPos = bPreviewTopSortedState ? SlotTopPositions[i] : SlotStartPositions[i];
			SetPlatformLocalPosition(i, PreviewPos);
		}
		DeactivateAllSwapTrails();
		if (bPreviewTopSortedState)
		{
			ApplyCompletedVisualStates();
		}
		else
		{
			ResetAllVisualStatesToIdle();
		}
	}
}

void ASortingPlatforms::BeginPlay()
{
	Super::BeginPlay();

	RebuildPlatformComponents();
	ComputeSlotLayout();
	BindTriggerEvents();

#if WITH_EDITORONLY_DATA
	if (TopPlatformPreviewBox)
	{
		TopPlatformPreviewBox->SetVisibility(false);
	}
	if (TopPlatformPreviewMesh)
	{
		TopPlatformPreviewMesh->SetVisibility(false);
	}
#endif

	const int32 NumPlatforms = Slots.Num();
	SlotToPlatform.SetNum(NumPlatforms);
	PlatformCurrentPositions.SetNum(NumPlatforms);

	if (NumPlatforms <= 0)
	{
		return;
	}

	if (bShuffleOnBeginPlay && NumPlatforms >= 2)
	{
		ShufflePlatformSlots(SlotToPlatform);
	}
	else
	{
		for (int32 i = 0; i < NumPlatforms; ++i)
		{
			SlotToPlatform[i] = i;
		}
	}

	for (int32 SlotIdx = 0; SlotIdx < NumPlatforms; ++SlotIdx)
	{
		const int32 PlatformIdx = SlotToPlatform[SlotIdx];
		SetPlatformLocalPosition(PlatformIdx, SlotStartPositions[SlotIdx]);
	}

	State = ERunState::Idle;
	bStartedByTestControl = false;
	MoveElapsed = 0.f;
	TotalSortDuration = 0.f;
	ActiveSortSpeedScale = 1.f;
	PlannedStepDurations.Reset();
	ConvergeElapsed = 0.f;
	StartDelayElapsed = 0.f;
	PlayerLeftElapsed = 0.f;
	DeactivateAllSwapTrails();
	ResetAllVisualStatesToIdle();
	EnsurePlayerTickOrder();
}

void ASortingPlatforms::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APawn* PrevPlayer = RegisteredTickPlayer.Get())
	{
		PrevPlayer->RemoveTickPrerequisiteActor(this);
		if (const ACharacter* PrevChar = Cast<ACharacter>(PrevPlayer))
		{
			if (UCharacterMovementComponent* MoveComp = PrevChar->GetCharacterMovement())
			{
				MoveComp->RemoveTickPrerequisiteActor(this);
			}
		}
	}
	RegisteredTickPlayer.Reset();
	if (MoveAudio)
	{
		MoveAudio->Stop();
		MoveAudio = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void ASortingPlatforms::BeginMoveSound()
{
	if (MoveStartSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, MoveStartSound, GetActorLocation());
	}
	if (MoveLoopSound && !MoveAudio)
	{
		MoveAudio = UGameplayStatics::SpawnSoundAttached(MoveLoopSound, GetRootComponent());
	}
}

void ASortingPlatforms::EndMoveSound()
{
	if (MoveAudio)
	{
		MoveAudio->FadeOut(0.2f, 0.f);
		MoveAudio = nullptr;
	}
	if (MoveStopSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, MoveStopSound, GetActorLocation());
	}
}

// ============================ 동적 컴포넌트 & 레이아웃 ============================

void ASortingPlatforms::RebuildPlatformComponents()
{
	// 이전 중복/고아 동적 컴포넌트 정리
	TArray<UActorComponent*> ExistingComps;
	GetComponents(ExistingComps);
	for (UActorComponent* Comp : ExistingComps)
	{
		if (!IsValid(Comp))
		{
			continue;
		}

		const bool bIsOurMesh = Comp->ComponentTags.Contains(TagSortPlatformMesh);
		const bool bIsOurOverlay = Comp->ComponentTags.Contains(TagSortOverlayMesh);
		const bool bIsOurTrigger = Comp->ComponentTags.Contains(TagSortPlatformTrigger);
		const bool bIsOurRim = Comp->ComponentTags.Contains(TagSortPlatformRim);
		const bool bIsOurTrail = Comp->ComponentTags.Contains(TagSortPlatformTrail);
		const bool bIsCompareBeam = Comp->ComponentTags.Contains(TagSortCompareBeam);

		if (bIsOurMesh)
		{
			UStaticMeshComponent* MeshComp = Cast<UStaticMeshComponent>(Comp);
			if (!MeshComp || !PlatformMeshes.Contains(MeshComp))
			{
				Comp->DestroyComponent();
			}
		}
		else if (bIsOurOverlay)
		{
			UStaticMeshComponent* OverlayComp = Cast<UStaticMeshComponent>(Comp);
			if (!OverlayComp || !PlatformOverlayMeshes.Contains(OverlayComp))
			{
				Comp->DestroyComponent();
			}
		}
		else if (bIsOurTrigger)
		{
			UBoxComponent* BoxComp = Cast<UBoxComponent>(Comp);
			if (!BoxComp || !PlatformTriggers.Contains(BoxComp))
			{
				Comp->DestroyComponent();
			}
		}
		else if (bIsOurRim)
		{
			// 이전 방식 사각 테두리 메시가 남아 있다면 정리
			Comp->DestroyComponent();
		}
		else if (bIsOurTrail)
		{
			UNiagaraComponent* TrailComp = Cast<UNiagaraComponent>(Comp);
			if (!TrailComp || !PlatformTrailComps.Contains(TrailComp))
			{
				Comp->DestroyComponent();
			}
		}
		else if (bIsCompareBeam)
		{
			// 제거된 비교 연결 빛줄기 세그먼트가 남아 있다면 정리
			Comp->DestroyComponent();
		}
	}

	// 무효 포인터 제거
	PlatformMeshes.RemoveAll([](const TObjectPtr<UStaticMeshComponent>& Comp) { return !IsValid(Comp); });
	PlatformOverlayMeshes.RemoveAll([](const TObjectPtr<UStaticMeshComponent>& Comp) { return !IsValid(Comp); });
	PlatformTriggers.RemoveAll([](const TObjectPtr<UBoxComponent>& Comp) { return !IsValid(Comp); });
	PlatformTrailComps.RemoveAll([](const TObjectPtr<UNiagaraComponent>& Comp) { return !IsValid(Comp); });

	const int32 DesiredCount = FMath::Max(Slots.Num(), 0);

	// 초과 컴포넌트 제거
	while (PlatformMeshes.Num() > DesiredCount)
	{
		if (UStaticMeshComponent* LastMesh = PlatformMeshes.Pop())
		{
			LastMesh->DestroyComponent();
		}
	}
	while (PlatformOverlayMeshes.Num() > DesiredCount)
	{
		if (UStaticMeshComponent* LastOverlay = PlatformOverlayMeshes.Pop())
		{
			LastOverlay->DestroyComponent();
		}
	}
	while (PlatformTriggers.Num() > DesiredCount)
	{
		if (UBoxComponent* LastTrigger = PlatformTriggers.Pop())
		{
			LastTrigger->DestroyComponent();
		}
	}
	while (PlatformTrailComps.Num() > DesiredCount)
	{
		if (UNiagaraComponent* LastTrail = PlatformTrailComps.Pop())
		{
			LastTrail->DestroyComponent();
		}
	}

	// 부족한 컴포넌트 생성
	while (PlatformMeshes.Num() < DesiredCount)
	{
		UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(this);
		MeshComp->ComponentTags.Add(TagSortPlatformMesh);
		MeshComp->SetupAttachment(SceneRoot);
		MeshComp->SetMobility(EComponentMobility::Movable);
		MeshComp->SetCollisionProfileName(TEXT("BlockAll"));
		MeshComp->SetSimulatePhysics(false);
		MeshComp->RegisterComponent();
		PlatformMeshes.Add(MeshComp);
	}

	while (PlatformOverlayMeshes.Num() < DesiredCount)
	{
		UStaticMeshComponent* OverlayComp = NewObject<UStaticMeshComponent>(this);
		OverlayComp->ComponentTags.Add(TagSortOverlayMesh);
		OverlayComp->SetupAttachment(SceneRoot);
		OverlayComp->SetMobility(EComponentMobility::Movable);
		OverlayComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OverlayComp->SetCollisionResponseToAllChannels(ECR_Ignore);
		OverlayComp->SetGenerateOverlapEvents(false);
		OverlayComp->SetCastShadow(false);
		OverlayComp->SetCanEverAffectNavigation(false);
		OverlayComp->bDisallowNanite = true;
		OverlayComp->SetForceDisableNanite(true);
		OverlayComp->SetVisibility(false);
		OverlayComp->RegisterComponent();
		PlatformOverlayMeshes.Add(OverlayComp);
	}

	while (PlatformTriggers.Num() < DesiredCount)
	{
		UBoxComponent* TriggerComp = NewObject<UBoxComponent>(this);
		TriggerComp->ComponentTags.Add(TagSortPlatformTrigger);
		TriggerComp->SetupAttachment(SceneRoot);
		TriggerComp->SetMobility(EComponentMobility::Movable);
		TriggerComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		TriggerComp->SetCollisionObjectType(ECC_WorldDynamic);
		TriggerComp->SetCollisionResponseToAllChannels(ECR_Ignore);
		TriggerComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		TriggerComp->SetCollisionResponseToChannel(BeamTraceChannel, ECR_Ignore);
		TriggerComp->SetGenerateOverlapEvents(true);
		TriggerComp->RegisterComponent();
		PlatformTriggers.Add(TriggerComp);
	}

	while (PlatformTrailComps.Num() < DesiredCount)
	{
		UNiagaraComponent* TrailComp = NewObject<UNiagaraComponent>(this);
		TrailComp->ComponentTags.Add(TagSortPlatformTrail);
		TrailComp->SetupAttachment(SceneRoot);
		TrailComp->SetAutoActivate(false);
		TrailComp->RegisterComponent();
		TrailComp->DeactivateImmediate();
		PlatformTrailComps.Add(TrailComp);
	}

	// 메시, 스케일, 머티리얼, 외곽 발광 껍질, 잔상, 트리거 크기 동기화
	PlatformMIDs.SetNum(DesiredCount);
	PlatformOverlayMIDs.SetNum(DesiredCount);
	PlatformOverlayScaleMuls.Init(OverlayBaseScaleMultiplier, DesiredCount);

	const FVector MeshBaseExtent = GetMeshBaseExtent();

	for (int32 Rank = 0; Rank < DesiredCount; ++Rank)
	{
		UStaticMeshComponent* MeshComp = PlatformMeshes[Rank];
		UStaticMeshComponent* OverlayComp = PlatformOverlayMeshes[Rank];
		UBoxComponent* TriggerComp = PlatformTriggers[Rank];
		UNiagaraComponent* TrailComp = PlatformTrailComps[Rank];
		if (!MeshComp || !OverlayComp || !TriggerComp || !TrailComp)
		{
			continue;
		}

		if (PlatformMeshAsset && MeshComp->GetStaticMesh() != PlatformMeshAsset)
		{
			MeshComp->SetStaticMesh(PlatformMeshAsset);
		}

		const float XYScale = GetRankXYScale(Rank);
		MeshComp->SetRelativeScale3D(FVector(XYScale, XYScale, PlatformThicknessZ));
		MeshComp->SetRelativeRotation(FRotator(0.f, RowYawAngleDeg, 0.f));
		MeshComp->SetOverlayMaterial(nullptr);

		if (PlatformMaterial)
		{
			MeshComp->SetMaterial(0, PlatformMaterial);
		}

		PlatformMIDs[Rank] = bTintPlatformMesh ? MeshComp->CreateDynamicMaterialInstance(0) : nullptr;

		// 외곽 발광 껍질 동기화 (Nanite 메시에서도 작동하며, Visibility 토글이라 런타임 PSO 멈춤 없음)
		if (PlatformMeshAsset && OverlayComp->GetStaticMesh() != PlatformMeshAsset)
		{
			OverlayComp->SetStaticMesh(PlatformMeshAsset);
		}
		OverlayComp->bDisallowNanite = true;
		OverlayComp->SetForceDisableNanite(true);
		OverlayComp->SetRelativeRotation(FRotator(0.f, RowYawAngleDeg, 0.f));

		if (bUseStateOverlay && OverlayMaterial)
		{
			PlatformOverlayMIDs[Rank] = UMaterialInstanceDynamic::Create(OverlayMaterial, this);
			const int32 NumMats = FMath::Max(OverlayComp->GetNumMaterials(), 1);
			for (int32 MatIdx = 0; MatIdx < NumMats; ++MatIdx)
			{
				OverlayComp->SetMaterial(MatIdx, PlatformOverlayMIDs[Rank]);
			}
		}
		else
		{
			PlatformOverlayMIDs[Rank] = nullptr;
		}
		OverlayComp->SetVisibility(false);
		UpdateOverlayMeshTransform(Rank, OverlayBaseScaleMultiplier, OverlayBaseScaleMultiplier);

		// 스왑 잔상 파티클 동기화
		TrailComp->SetAsset(bUseSwapTrail ? SwapTrailSystem.Get() : nullptr);
		TrailComp->SetRelativeScale3D(FVector(SwapTrailScale));
		TrailComp->DeactivateImmediate();

		// 트리거는 발판 위쪽 공간을 덮되, 빔 채널은 무시
		const float HalfX = MeshBaseExtent.X * XYScale + 12.f;
		const float HalfY = MeshBaseExtent.Y * XYScale + 12.f;
		const float HalfZ = FMath::Max(TriggerHeight * 0.5f, 20.f);
		TriggerComp->SetBoxExtent(FVector(HalfX, HalfY, HalfZ), false);
		TriggerComp->SetRelativeRotation(FRotator(0.f, RowYawAngleDeg, 0.f));
		TriggerComp->SetCollisionResponseToChannel(BeamTraceChannel, ECR_Ignore);
	}
}

void ASortingPlatforms::BindTriggerEvents()
{
	for (UBoxComponent* TriggerComp : PlatformTriggers)
	{
		if (IsValid(TriggerComp))
		{
			TriggerComp->OnComponentBeginOverlap.AddUniqueDynamic(this, &ASortingPlatforms::OnPlatformTriggerBeginOverlap);
		}
	}
}

float ASortingPlatforms::GetRankXYScale(int32 Rank) const
{
	const int32 N = Slots.Num();
	if (N <= 0)
	{
		return SmallestPlatformXYScale;
	}

	const int32 ClampedRank = FMath::Clamp(Rank, 0, N - 1);
	if (Slots[ClampedRank].bOverridePlatformXYScale)
	{
		return FMath::Max(Slots[ClampedRank].CustomPlatformXYScale, 0.2f);
	}

	// Rank 0 = 가장 큰 발판(끝에서 가장 멀어짐), Rank N-1 = 가장 작은 발판(끝에 가장 가까움)
	return FMath::Max(SmallestPlatformXYScale + static_cast<float>(N - 1 - ClampedRank) * PlatformScaleStep, 0.2f);
}

FVector ASortingPlatforms::GetMeshBaseExtent() const
{
	if (PlatformMeshAsset)
	{
		const FVector Extent = PlatformMeshAsset->GetBoundingBox().GetExtent();
		if (!Extent.IsNearlyZero())
		{
			return Extent;
		}
	}
	return FVector(50.f, 50.f, 50.f);
}

FVector ASortingPlatforms::GetRowHorizDir() const
{
	const float Rad = FMath::DegreesToRadians(RowYawAngleDeg);
	return FVector(FMath::Cos(Rad), FMath::Sin(Rad), 0.f);
}

FVector ASortingPlatforms::GetRowSideDir() const
{
	const float Rad = FMath::DegreesToRadians(RowYawAngleDeg);
	return FVector(-FMath::Sin(Rad), FMath::Cos(Rad), 0.f);
}

void ASortingPlatforms::ComputeSlotLayout()
{
	const int32 N = Slots.Num();
	SlotStartPositions.SetNum(N);
	SlotTopPositions.SetNum(N);
	SlotTotalMoveDists.SetNum(N);
	MaxSlotMoveDist = 0.f;

	if (N <= 0)
	{
		return;
	}

	const FVector RowDir = GetRowHorizDir();
	const FVector MeshExtent = GetMeshBaseExtent();
	const float BaseRadius = FMath::Max(MeshExtent.X, MeshExtent.Y);

	// 초기 상태 기본 스텝
	float StartHorizStep = StartHorizontalSpacing;
	float StartVertStep = StartVerticalSpacing;
	if (LayoutMode == ESortLayoutMode::DistanceAndAngle)
	{
		const float StartRad = FMath::DegreesToRadians(StartElevationAngleDeg);
		StartHorizStep = StartSlotDistance * FMath::Cos(StartRad);
		StartVertStep = StartSlotDistance * FMath::Sin(StartRad);
	}

	// 초기 상태에서도 가장 큰 두 발판이 서로 겹치지 않도록 최소 간격 보장
	if (bIncludePlatformEdgeClearance && N >= 2)
	{
		float MaxScale0 = 0.f;
		float MaxScale1 = 0.f;
		for (int32 r = 0; r < N; ++r)
		{
			const float Sc = GetRankXYScale(r);
			if (Sc >= MaxScale0)
			{
				MaxScale1 = MaxScale0;
				MaxScale0 = Sc;
			}
			else if (Sc > MaxScale1)
			{
				MaxScale1 = Sc;
			}
		}
		const float MinNonOverlapStep = BaseRadius * (MaxScale0 + MaxScale1) + 40.f;
		StartHorizStep = FMath::Max(StartHorizStep, MinNonOverlapStep);
	}

	// 최종(상승+확산) 상태 기본 스텝
	float TopHorizStep = TopHorizontalSpacing;
	float TopVertStep = TopVerticalSpacing;
	if (LayoutMode == ESortLayoutMode::DistanceAndAngle)
	{
		const float TopRad = FMath::DegreesToRadians(TopElevationAngleDeg);
		TopHorizStep = TopSlotDistance * FMath::Cos(TopRad);
		TopVertStep = TopSlotDistance * FMath::Sin(TopRad);
	}

	float AccumTopHoriz = 0.f;
	float AccumTopZ = BaseTopHeight;

	for (int32 s = 0; s < N; ++s)
	{
		// 1) 초기 슬롯 위치
		FVector StartPos = RowDir * (static_cast<float>(s) * StartHorizStep);
		StartPos.Z = Slots[s].bOverrideStartZ
			? Slots[s].CustomStartZ
			: (static_cast<float>(s) * StartVertStep);
		SlotStartPositions[s] = StartPos;

		// 2) 최종(상승+확산) 슬롯 위치
		if (s > 0)
		{
			float EdgeBonus = 0.f;
			if (bIncludePlatformEdgeClearance)
			{
				// 정렬 완료 시 Slot s-1에는 Rank s-1, Slot s에는 Rank s가 놓이므로 두 발판의 반폭 합을 더해 모서리 여백 확보
				EdgeBonus = BaseRadius * (GetRankXYScale(s - 1) + GetRankXYScale(s));
			}
			AccumTopHoriz += TopHorizStep + EdgeBonus;
			AccumTopZ += TopVertStep;
		}

		FVector TopPos = RowDir * AccumTopHoriz;
		TopPos.Z = Slots[s].bOverrideMaxHeight ? Slots[s].CustomMaxHeight : AccumTopZ;
		SlotTopPositions[s] = TopPos;

		const float MoveDist = FVector::Dist(StartPos, TopPos);
		SlotTotalMoveDists[s] = MoveDist;
		MaxSlotMoveDist = FMath::Max(MaxSlotMoveDist, MoveDist);
	}
}

float ASortingPlatforms::GetSlotSpreadSignedOffset(int32 SlotIndex) const
{
	if (PerpendicularSpread <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}

	switch (SpreadMode)
	{
	case ESortSpreadMode::ZigZag:
		return (SlotIndex % 2 == 0) ? -PerpendicularSpread : PerpendicularSpread;
	case ESortSpreadMode::Back:
		// 슬롯 0은 원점(0), 뒤로 갈수록 -Y로 일정 간격씩 쭉 빠져 대각선 배열 형성
		return -static_cast<float>(SlotIndex) * PerpendicularSpread;
	case ESortSpreadMode::Front:
		// 슬롯 0은 원점(0), 앞으로 갈수록 +Y로 일정 간격씩 쭉 빠져 대각선 배열 형성
		return static_cast<float>(SlotIndex) * PerpendicularSpread;
	default:
		return 0.f;
	}
}

float ASortingPlatforms::GetOpenSpreadWeightAtTime(float InMoveElapsed) const
{
	if (PerpendicularSpread <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	if (SpreadOpenDuration <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}
	const float RawOpen = FMath::Clamp(InMoveElapsed / SpreadOpenDuration, 0.f, 1.f);
	return FMath::SmoothStep(0.f, 1.f, RawOpen);
}

float ASortingPlatforms::GetCurrentOpenSpreadWeight() const
{
	return GetOpenSpreadWeightAtTime(MoveElapsed);
}

float ASortingPlatforms::GetEffectiveSlotExpandSpeed() const
{
	if (bUseFixedAscendDuration && MaxSlotMoveDist > KINDA_SMALL_NUMBER)
	{
		return MaxSlotMoveDist / FMath::Max(TargetAscendDuration, 0.1f);
	}
	return FMath::Max(SlotExpandSpeed, 1.f);
}

FVector ASortingPlatforms::GetSlotLivePositionWithDuration(int32 SlotIndex, float InMoveElapsed, float InTotalDuration, float SpreadWeight) const
{
	if (!SlotStartPositions.IsValidIndex(SlotIndex) || !SlotTopPositions.IsValidIndex(SlotIndex))
	{
		return FVector::ZeroVector;
	}

	const float TotalDist = SlotTotalMoveDists[SlotIndex];
	float RawAlpha = 1.f;
	if (bSyncElevationWithSortCompletion && InTotalDuration > KINDA_SMALL_NUMBER)
	{
		RawAlpha = FMath::Clamp(InMoveElapsed / InTotalDuration, 0.f, 1.f);
	}
	else if (TotalDist > KINDA_SMALL_NUMBER)
	{
		const float EffectiveSpeed = GetEffectiveSlotExpandSpeed();
		RawAlpha = (EffectiveSpeed > KINDA_SMALL_NUMBER)
			? FMath::Clamp((InMoveElapsed * EffectiveSpeed) / TotalDist, 0.f, 1.f)
			: 1.f;
	}

	const float SmoothAlpha = FMath::SmoothStep(0.f, 1.f, RawAlpha);
	const FVector BasePos = FMath::Lerp(SlotStartPositions[SlotIndex], SlotTopPositions[SlotIndex], SmoothAlpha);

	const float SignedSpread = GetSlotSpreadSignedOffset(SlotIndex) * FMath::Clamp(SpreadWeight, 0.f, 1.f);
	return BasePos + GetRowSideDir() * SignedSpread;
}

FVector ASortingPlatforms::GetSlotLivePosition(int32 SlotIndex, float InMoveElapsed, float SpreadWeight) const
{
	return GetSlotLivePositionWithDuration(SlotIndex, InMoveElapsed, TotalSortDuration, SpreadWeight);
}

bool ASortingPlatforms::AreAllSlotsAtTop(float InMoveElapsed) const
{
	if (bSyncElevationWithSortCompletion && TotalSortDuration > KINDA_SMALL_NUMBER)
	{
		return InMoveElapsed >= TotalSortDuration - KINDA_SMALL_NUMBER;
	}

	const float Travelled = InMoveElapsed * GetEffectiveSlotExpandSpeed();
	for (float Dist : SlotTotalMoveDists)
	{
		if (Travelled < Dist - KINDA_SMALL_NUMBER)
		{
			return false;
		}
	}
	return true;
}

void ASortingPlatforms::SetPlatformLocalPosition(int32 PlatformIndex, const FVector& LocalPos)
{
	if (!PlatformMeshes.IsValidIndex(PlatformIndex) || !PlatformTriggers.IsValidIndex(PlatformIndex))
	{
		return;
	}

	if (PlatformCurrentPositions.IsValidIndex(PlatformIndex))
	{
		PlatformCurrentPositions[PlatformIndex] = LocalPos;
	}

	if (UStaticMeshComponent* MeshComp = PlatformMeshes[PlatformIndex])
	{
		// TeleportPhysics로 물리 바디 잔여 속도(밀어내는 힘)를 제거하면서도 UpdateBasedMovement는 Transform 변화량으로 플레이어를 정상 동반 이동시킴
		MeshComp->SetRelativeLocation(LocalPos, false, nullptr, ETeleportType::TeleportPhysics);
	}

	float TopZOffset = 50.f * PlatformThicknessZ;
	float CenterZOffset = 0.f;
	FVector CenterOffsetXY = FVector::ZeroVector;
	if (PlatformMeshAsset)
	{
		const FBox LocalBox = PlatformMeshAsset->GetBoundingBox();
		TopZOffset = LocalBox.Max.Z * PlatformThicknessZ;
		CenterZOffset = LocalBox.GetCenter().Z * PlatformThicknessZ;

		const float XYScale = GetRankXYScale(PlatformIndex);
		CenterOffsetXY = FVector(LocalBox.GetCenter().X * XYScale, LocalBox.GetCenter().Y * XYScale, 0.f);
	}
	const FVector RotatedOffsetXY = FRotator(0.f, RowYawAngleDeg, 0.f).RotateVector(CenterOffsetXY);

	if (UBoxComponent* TriggerComp = PlatformTriggers[PlatformIndex])
	{
		const FVector TriggerPos = LocalPos + RotatedOffsetXY + FVector(0.f, 0.f, TopZOffset + TriggerHeight * 0.5f);
		TriggerComp->SetRelativeLocation(TriggerPos, false, nullptr, ETeleportType::TeleportPhysics);
	}

	if (PlatformTrailComps.IsValidIndex(PlatformIndex) && IsValid(PlatformTrailComps[PlatformIndex]))
	{
		const FVector TrailPos = LocalPos + RotatedOffsetXY + FVector(0.f, 0.f, CenterZOffset);
		PlatformTrailComps[PlatformIndex]->SetRelativeLocation(TrailPos, false, nullptr, ETeleportType::TeleportPhysics);
	}

	const float CurOverlayScale = PlatformOverlayScaleMuls.IsValidIndex(PlatformIndex)
		? PlatformOverlayScaleMuls[PlatformIndex]
		: OverlayBaseScaleMultiplier;
	UpdateOverlayMeshTransform(PlatformIndex, CurOverlayScale, CurOverlayScale);
}

void ASortingPlatforms::UpdateOverlayMeshTransform(int32 PlatformIndex, float ScaleMulXY, float ScaleMulZ)
{
	if (!PlatformOverlayMeshes.IsValidIndex(PlatformIndex) || !IsValid(PlatformOverlayMeshes[PlatformIndex]))
	{
		return;
	}

	UStaticMeshComponent* OverlayComp = PlatformOverlayMeshes[PlatformIndex];
	const float XYScale = GetRankXYScale(PlatformIndex);
	const FVector BaseScale(XYScale, XYScale, PlatformThicknessZ);
	const FVector TargetScale(XYScale * ScaleMulXY, XYScale * ScaleMulXY, PlatformThicknessZ * ScaleMulZ);

	FVector RotatedCenterShift = FVector::ZeroVector;
	if (PlatformMeshAsset)
	{
		const FBox LocalBox = PlatformMeshAsset->GetBoundingBox();
		const FVector BaseCenter = LocalBox.GetCenter() * BaseScale;
		const FVector TargetCenter = LocalBox.GetCenter() * TargetScale;
		RotatedCenterShift = FRotator(0.f, RowYawAngleDeg, 0.f).RotateVector(BaseCenter - TargetCenter);
	}

	const FVector LocalPos = PlatformCurrentPositions.IsValidIndex(PlatformIndex)
		? PlatformCurrentPositions[PlatformIndex]
		: FVector::ZeroVector;

	OverlayComp->SetRelativeScale3D(TargetScale);
	OverlayComp->SetRelativeLocation(LocalPos + RotatedCenterShift, false, nullptr, ETeleportType::TeleportPhysics);
}

void ASortingPlatforms::ApplyPlatformVisualState(int32 PlatformIndex, bool bActiveState, const FLinearColor& Color, float Intensity, float PulseAlpha)
{
	const float ClampedPulse = FMath::Clamp(PulseAlpha, 0.f, 1.f);
	const float TargetShellMul = FMath::Lerp(OverlayBaseScaleMultiplier, CompareOverlayScaleMultiplier, ClampedPulse);

	if (PlatformOverlayScaleMuls.IsValidIndex(PlatformIndex))
	{
		PlatformOverlayScaleMuls[PlatformIndex] = TargetShellMul;
	}

	if (PlatformOverlayMeshes.IsValidIndex(PlatformIndex) && IsValid(PlatformOverlayMeshes[PlatformIndex]))
	{
		UStaticMeshComponent* OverlayComp = PlatformOverlayMeshes[PlatformIndex];
		UMaterialInstanceDynamic* OverlayMID = PlatformOverlayMIDs.IsValidIndex(PlatformIndex)
			? PlatformOverlayMIDs[PlatformIndex].Get()
			: nullptr;
		const bool bShouldShow = bUseStateOverlay && (bActiveState || !bHideOverlayWhenIdle) && (OverlayMID != nullptr);

		if (bShouldShow && OverlayMID)
		{
			OverlayMID->SetVectorParameterValue(ColorParamName, Color);
			OverlayMID->SetScalarParameterValue(IntensityParamName, Intensity);
			OverlayMID->SetScalarParameterValue(PulseParamName, ClampedPulse);
			UpdateOverlayMeshTransform(PlatformIndex, TargetShellMul, TargetShellMul);
		}

		if (OverlayComp->IsVisible() != bShouldShow)
		{
			OverlayComp->SetVisibility(bShouldShow);
		}
	}

	if (bTintPlatformMesh && PlatformMIDs.IsValidIndex(PlatformIndex))
	{
		if (UMaterialInstanceDynamic* MeshMID = PlatformMIDs[PlatformIndex])
		{
			MeshMID->SetVectorParameterValue(ColorParamName, Color);
			MeshMID->SetScalarParameterValue(IntensityParamName, Intensity);
			MeshMID->SetScalarParameterValue(PulseParamName, ClampedPulse);
		}
	}
}

void ASortingPlatforms::ResetAllVisualStatesToIdle()
{
	for (int32 i = 0; i < PlatformMeshes.Num(); ++i)
	{
		ApplyPlatformVisualState(i, false, IdleColor, IdleOverlayIntensity, 0.f);
	}
}

void ASortingPlatforms::ApplyCompletedVisualStates()
{
	for (int32 i = 0; i < PlatformMeshes.Num(); ++i)
	{
		ApplyPlatformVisualState(i, true, CompletedColor, CompletedOverlayIntensity, 0.f);
	}
}

void ASortingPlatforms::SetPlatformTrailActive(int32 PlatformIndex, bool bActive)
{
	if (!PlatformTrailComps.IsValidIndex(PlatformIndex))
	{
		return;
	}

	if (UNiagaraComponent* TrailComp = PlatformTrailComps[PlatformIndex])
	{
		if (bUseSwapTrail && bActive && SwapTrailSystem)
		{
			if (TrailComp->GetAsset() != SwapTrailSystem)
			{
				TrailComp->SetAsset(SwapTrailSystem);
			}
			TrailComp->SetRelativeScale3D(FVector(SwapTrailScale));
			if (!TrailComp->IsActive())
			{
				TrailComp->Activate(true);
			}
		}
		else if ((!bUseSwapTrail || !bActive) && TrailComp->IsActive())
		{
			TrailComp->Deactivate();
		}
	}
}

void ASortingPlatforms::DeactivateAllSwapTrails()
{
	for (UNiagaraComponent* TrailComp : PlatformTrailComps)
	{
		if (IsValid(TrailComp) && TrailComp->IsActive())
		{
			TrailComp->Deactivate();
		}
	}
}

// ============================ 셔플 & 4종 정렬 스텝 생성 ============================

void ASortingPlatforms::ShufflePlatformSlots(TArray<int32>& OutSlotToPlatform) const
{
	const int32 N = Slots.Num();
	OutSlotToPlatform.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		OutSlotToPlatform[i] = i;
	}

	if (N < 2)
	{
		return;
	}

	auto IsAlreadySorted = [](const TArray<int32>& Order) -> bool
	{
		for (int32 i = 0; i < Order.Num(); ++i)
		{
			if (Order[i] != i)
			{
				return false;
			}
		}
		return true;
	};

	auto CountInversions = [](const TArray<int32>& Order) -> int32
	{
		int32 Inversions = 0;
		for (int32 i = 0; i < Order.Num(); ++i)
		{
			for (int32 j = i + 1; j < Order.Num(); ++j)
			{
				if (Order[i] > Order[j])
				{
					++Inversions;
				}
			}
		}
		return Inversions;
	};

	// 선택 정렬은 최대 N-1회 스왑만 발생하므로 최소 요구 스왑 수를 N-1 이하로 자동 보정
	const int32 EffectiveMinSwaps = (AlgorithmType == ESortAlgorithmType::Selection)
		? FMath::Clamp(MinShuffleSwaps, 1, N - 1)
		: FMath::Max(MinShuffleSwaps, 1);

	TArray<int32> Candidate = OutSlotToPlatform;
	TArray<int32> BestCandidate = OutSlotToPlatform;
	int32 BestSwapCount = -1;
	int32 BestInversionCount = -1;
	TArray<FSortStep> SimSteps;

	// 최소 스왑 수 이상인 초기 상태를 우선 채택, 못 찾으면 가장 많이 섞인 후보 사용
	constexpr int32 MaxAttempts = 32;
	for (int32 Attempt = 0; Attempt < MaxAttempts; ++Attempt)
	{
		for (int32 i = 0; i < N; ++i)
		{
			Candidate[i] = i;
		}
		for (int32 i = N - 1; i > 0; --i)
		{
			const int32 j = FMath::RandRange(0, i);
			Candidate.Swap(i, j);
		}

		if (IsAlreadySorted(Candidate))
		{
			continue;
		}

		BuildSortStepsForOrder(Candidate, SimSteps);
		int32 SwapCount = 0;
		for (const FSortStep& Step : SimSteps)
		{
			if (Step.Type == EStepType::Swap)
			{
				++SwapCount;
			}
		}
		const int32 InvCount = CountInversions(Candidate);

		if (SwapCount > BestSwapCount || (SwapCount == BestSwapCount && InvCount > BestInversionCount))
		{
			BestSwapCount = SwapCount;
			BestInversionCount = InvCount;
			BestCandidate = Candidate;
		}

		if (SwapCount >= EffectiveMinSwaps)
		{
			break;
		}
	}

	OutSlotToPlatform = MoveTemp(BestCandidate);

	// 극히 드물게 정렬 상태가 유지됐다면 양 끝 강제 교환
	if (IsAlreadySorted(OutSlotToPlatform))
	{
		OutSlotToPlatform.Swap(0, N - 1);
	}
}

void ASortingPlatforms::BuildSortSteps()
{
	BuildSortStepsForOrder(SlotToPlatform, SortSteps);
}

void ASortingPlatforms::BuildSortStepsForOrder(const TArray<int32>& Order, TArray<FSortStep>& OutSteps) const
{
	OutSteps.Reset();
	const int32 N = Order.Num();
	if (N < 2)
	{
		return;
	}

	TArray<int32> Sim = Order;

	switch (AlgorithmType)
	{
	case ESortAlgorithmType::Bubble:
		BuildBubbleSteps(Sim, OutSteps);
		break;
	case ESortAlgorithmType::Selection:
		BuildSelectionSteps(Sim, OutSteps);
		break;
	case ESortAlgorithmType::Insertion:
		BuildInsertionSteps(Sim, OutSteps);
		break;
	case ESortAlgorithmType::Quick:
		BuildQuickSteps(Sim, 0, N - 1, OutSteps);
		break;
	default:
		BuildSelectionSteps(Sim, OutSteps);
		break;
	}
}

void ASortingPlatforms::BuildBubbleSteps(TArray<int32>& Sim, TArray<FSortStep>& OutSteps) const
{
	const int32 N = Sim.Num();
	for (int32 Pass = 0; Pass < N - 1; ++Pass)
	{
		bool bSwapped = false;
		for (int32 j = 0; j < N - 1 - Pass; ++j)
		{
			OutSteps.Add({ EStepType::Compare, j, j + 1, INDEX_NONE });
			if (Sim[j] > Sim[j + 1])
			{
				OutSteps.Add({ EStepType::Swap, j, j + 1, INDEX_NONE });
				Sim.Swap(j, j + 1);
				bSwapped = true;
			}
		}
		if (!bSwapped)
		{
			break;
		}
	}
}

void ASortingPlatforms::BuildSelectionSteps(TArray<int32>& Sim, TArray<FSortStep>& OutSteps) const
{
	const int32 N = Sim.Num();
	for (int32 i = 0; i < N - 1; ++i)
	{
		int32 MinIdx = i;
		for (int32 j = i + 1; j < N; ++j)
		{
			OutSteps.Add({ EStepType::Compare, MinIdx, j, INDEX_NONE, MinIdx });
			if (Sim[j] < Sim[MinIdx])
			{
				MinIdx = j;
			}
		}
		if (MinIdx != i)
		{
			OutSteps.Add({ EStepType::Swap, i, MinIdx, INDEX_NONE });
			Sim.Swap(i, MinIdx);
		}
	}
}

void ASortingPlatforms::BuildInsertionSteps(TArray<int32>& Sim, TArray<FSortStep>& OutSteps) const
{
	const int32 N = Sim.Num();
	for (int32 i = 1; i < N; ++i)
	{
		int32 j = i;
		while (j > 0)
		{
			OutSteps.Add({ EStepType::Compare, j - 1, j, INDEX_NONE });
			if (Sim[j - 1] > Sim[j])
			{
				OutSteps.Add({ EStepType::Swap, j - 1, j, INDEX_NONE });
				Sim.Swap(j - 1, j);
				--j;
			}
			else
			{
				break;
			}
		}
	}
}

void ASortingPlatforms::BuildQuickSteps(TArray<int32>& Sim, int32 Low, int32 High, TArray<FSortStep>& OutSteps) const
{
	if (Low >= High)
	{
		return;
	}

	const int32 PivotSlot = High;
	int32 i = Low;

	for (int32 j = Low; j < High; ++j)
	{
		OutSteps.Add({ EStepType::Compare, j, PivotSlot, PivotSlot });
		if (Sim[j] < Sim[PivotSlot])
		{
			if (i != j)
			{
				OutSteps.Add({ EStepType::Swap, i, j, PivotSlot });
				Sim.Swap(i, j);
			}
			++i;
		}
	}

	if (i != PivotSlot)
	{
		OutSteps.Add({ EStepType::Swap, i, PivotSlot, PivotSlot });
		Sim.Swap(i, PivotSlot);
	}

	BuildQuickSteps(Sim, Low, i - 1, OutSteps);
	BuildQuickSteps(Sim, i + 1, High, OutSteps);
}

float ASortingPlatforms::SimulateSortTimeline(float CandidateTotalDuration, float SpeedScale, TArray<float>& OutStepDurations) const
{
	const float SafeScale = FMath::Max(SpeedScale, KINDA_SMALL_NUMBER);
	const float SafeCompare = FMath::Max(CompareDelay, 0.01f);
	const float SafeSwapSpeed = FMath::Max(SwapMoveSpeed, 50.f);
	const float SafeMinSwap = MinSwapDuration;
	const float SafeMaxSwap = FMath::Max(MinSwapDuration, MaxSwapDuration);

	OutStepDurations.SetNum(SortSteps.Num());
	float Elapsed = 0.f;

	for (int32 i = 0; i < SortSteps.Num(); ++i)
	{
		const FSortStep& Step = SortSteps[i];
		float StepDur = SafeCompare / SafeScale;

		if (Step.Type == EStepType::Swap)
		{
			float SwapDist = 0.f;
			if (SlotStartPositions.IsValidIndex(Step.SlotA) && SlotStartPositions.IsValidIndex(Step.SlotB))
			{
				const float SpreadW = GetOpenSpreadWeightAtTime(Elapsed);
				const FVector PosA = GetSlotLivePositionWithDuration(Step.SlotA, Elapsed, CandidateTotalDuration, SpreadW);
				const FVector PosB = GetSlotLivePositionWithDuration(Step.SlotB, Elapsed, CandidateTotalDuration, SpreadW);
				SwapDist = FVector::Dist(PosA, PosB);
			}
			const float BaseSwapDur = FMath::Clamp(SwapDist / SafeSwapSpeed, SafeMinSwap, SafeMaxSwap);
			StepDur = BaseSwapDur / SafeScale;
		}

		OutStepDurations[i] = StepDur;
		Elapsed += StepDur;
	}

	return Elapsed;
}

void ASortingPlatforms::PrepareSortSchedule()
{
	PlannedStepDurations.Reset();
	TotalSortDuration = 0.f;
	ActiveSortSpeedScale = 1.f;

	if (SortSteps.Num() <= 0)
	{
		return;
	}

	const float DesiredAscendDuration = bUseFixedAscendDuration
		? FMath::Max(TargetAscendDuration, 0.1f)
		: ((MaxSlotMoveDist > KINDA_SMALL_NUMBER && SlotExpandSpeed > KINDA_SMALL_NUMBER)
			? (MaxSlotMoveDist / SlotExpandSpeed)
			: 1.0f);

	const float MinScale = FMath::Clamp(MinSortSpeedScale, 0.05f, 1.0f);
	const float MaxScale = FMath::Max(MinScale, MaxSortSpeedScale);

	float CandidateDuration = DesiredAscendDuration;
	float SpeedScale = 1.0f;
	TArray<float> TempDurations;

	// 고정점 반복으로 목표 상승 시간(또는 고정 시간)과 스왑 거리 기반 총 정렬 시간을 함께 수렴
	for (int32 Iter = 0; Iter < 5; ++Iter)
	{
		const float SimDuration = SimulateSortTimeline(CandidateDuration, SpeedScale, TempDurations);
		if (!bMatchTargetAscendDuration)
		{
			SpeedScale = 1.0f;
			CandidateDuration = SimDuration;
			continue;
		}

		const float DesiredNewScale = SpeedScale * (SimDuration / FMath::Max(DesiredAscendDuration, 0.1f));
		const float NewScale = bClampSortSpeedScale
			? FMath::Clamp(DesiredNewScale, MinScale, MaxScale)
			: FMath::Max(DesiredNewScale, 0.01f);

		CandidateDuration = SimDuration * (SpeedScale / NewScale);
		SpeedScale = NewScale;
	}

	ActiveSortSpeedScale = SpeedScale;
	TotalSortDuration = SimulateSortTimeline(CandidateDuration, ActiveSortSpeedScale, PlannedStepDurations);
}

// ============================ 공개/테스트 제어 ============================

void ASortingPlatforms::TestStartSort()
{
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	if (State == ERunState::Idle || State == ERunState::StartDelay)
	{
		BeginSortingInternal(true);
	}
}

void ASortingPlatforms::TestResetAndShuffle()
{
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	BeginResetInternal();
}

void ASortingPlatforms::StartSorting()
{
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	if (State == ERunState::Idle || State == ERunState::StartDelay)
	{
		BeginSortingInternal(false);
	}
}

void ASortingPlatforms::StartResetToRandom()
{
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	BeginResetInternal();
}

void ASortingPlatforms::OnPlatformTriggerBeginOverlap(
	UPrimitiveComponent* OverlappedComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	APawn* OverlappingPawn = Cast<APawn>(OtherActor);
	if (!OverlappingPawn || !OverlappingPawn->IsPlayerControlled())
	{
		return;
	}

	// 리셋 카운트다운 중 다시 올라오면 취소
	PlayerLeftElapsed = 0.f;

	if (State == ERunState::Idle && Slots.Num() > 0)
	{
		bStartedByTestControl = false;
		if (StartDelaySeconds <= KINDA_SMALL_NUMBER)
		{
			BeginSortingInternal(false);
		}
		else
		{
			StartDelayElapsed = 0.f;
			State = ERunState::StartDelay;
		}
	}
}

void ASortingPlatforms::BeginSortingInternal(bool bFromTestControl)
{
	if (Slots.Num() <= 0)
	{
		return;
	}

	ComputeSlotLayout();
	BuildSortSteps();
	PrepareSortSchedule();

	bStartedByTestControl = bFromTestControl;
	CurrentStepIndex = 0;
	StepElapsed = 0.f;
	MoveElapsed = 0.f;
	ConvergeElapsed = 0.f;
	PlayerLeftElapsed = 0.f;
	bSwapStepInitialized = false;
	State = ERunState::Sorting;

	DeactivateAllSwapTrails();
	ResetAllVisualStatesToIdle();
	BeginMoveSound();
	OnSortingStarted(AlgorithmType, SortSteps.Num());
}

void ASortingPlatforms::BeginResetInternal()
{
	const int32 N = Slots.Num();
	if (N <= 0)
	{
		return;
	}

	ComputeSlotLayout();
	ShufflePlatformSlots(ResetTargetSlotToPlatform);

	ResetStartPositions.SetNum(N);
	ResetEndPositions.SetNum(N);

	float MaxTravelDist = 0.f;
	for (int32 NewSlot = 0; NewSlot < N; ++NewSlot)
	{
		const int32 PlatformIdx = ResetTargetSlotToPlatform[NewSlot];
		const FVector CurrentPos = PlatformCurrentPositions.IsValidIndex(PlatformIdx)
			? PlatformCurrentPositions[PlatformIdx]
			: SlotStartPositions[NewSlot];

		ResetStartPositions[PlatformIdx] = CurrentPos;
		ResetEndPositions[PlatformIdx] = SlotStartPositions[NewSlot];
		MaxTravelDist = FMath::Max(MaxTravelDist, FVector::Dist(CurrentPos, SlotStartPositions[NewSlot]));
	}

	ResetDuration = FMath::Clamp(
		MaxTravelDist / FMath::Max(ResetMoveSpeed, 50.f),
		MinResetDuration,
		FMath::Max(MinResetDuration, MaxResetDuration));
	ResetElapsed = 0.f;
	TotalSortDuration = 0.f;
	ActiveSortSpeedScale = 1.f;
	PlannedStepDurations.Reset();
	ConvergeElapsed = 0.f;
	PlayerLeftElapsed = 0.f;
	bSwapStepInitialized = false;
	bStartedByTestControl = false;
	State = ERunState::Resetting;

	DeactivateAllSwapTrails();
	ResetAllVisualStatesToIdle();
	BeginMoveSound();
}

void ASortingPlatforms::EnterConvergingOrFinish()
{
	DeactivateAllSwapTrails();

	ConvergeStartSpreadWeight = GetCurrentOpenSpreadWeight();
	if (ConvergeStartSpreadWeight <= KINDA_SMALL_NUMBER || ConvergeDuration <= KINDA_SMALL_NUMBER)
	{
		FinishSortingAndExpansion();
		return;
	}

	ResetAllVisualStatesToIdle();
	ConvergeElapsed = 0.f;
	State = ERunState::Converging;
}

void ASortingPlatforms::FinishSortingAndExpansion()
{
	DeactivateAllSwapTrails();

	// 최종 위치 정확히 정렬 안착
	for (int32 SlotIdx = 0; SlotIdx < SlotToPlatform.Num(); ++SlotIdx)
	{
		SetPlatformLocalPosition(SlotToPlatform[SlotIdx], SlotTopPositions[SlotIdx]);
	}

	State = ERunState::Completed;
	PlayerLeftElapsed = 0.f;
	ApplyCompletedVisualStates();
	EndMoveSound();

	if (CompleteBurstSystem)
	{
		const FTransform ActorXf = GetActorTransform();
		for (int32 SlotIdx = 0; SlotIdx < SlotTopPositions.Num(); ++SlotIdx)
		{
			const FVector WorldPos = ActorXf.TransformPosition(SlotTopPositions[SlotIdx] + FVector(0.f, 0.f, 40.f));
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(
				GetWorld(),
				CompleteBurstSystem,
				WorldPos,
				FRotator::ZeroRotator,
				FVector(CompleteBurstScale),
				true,
				true);
		}
	}

	OnSortingCompleted();
}

// ============================ Tick 상태 머신 ============================

void ASortingPlatforms::EnsurePlayerTickOrder()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	if (!PlayerPawn || RegisteredTickPlayer.Get() == PlayerPawn)
	{
		return;
	}

	// 발판이 항상 플레이어 및 CharacterMovementComponent보다 먼저 이동한 뒤 BasedMovement가 따라오도록 틱 순서 고정
	PlayerPawn->AddTickPrerequisiteActor(this);
	if (const ACharacter* PlayerChar = Cast<ACharacter>(PlayerPawn))
	{
		if (UCharacterMovementComponent* MoveComp = PlayerChar->GetCharacterMovement())
		{
			MoveComp->AddTickPrerequisiteActor(this);
		}
	}
	RegisteredTickPlayer = PlayerPawn;
}

void ASortingPlatforms::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (Slots.Num() <= 0)
	{
		return;
	}

	EnsurePlayerTickOrder();
	TickInGameTestControls();

	const bool bPlayerPresent = IsPlayerOnAnyPlatform();
	if (bPlayerPresent)
	{
		PlayerLeftElapsed = 0.f;
	}

	switch (State)
	{
	case ERunState::Idle:
		break;

	case ERunState::StartDelay:
		if (!bPlayerPresent)
		{
			State = ERunState::Idle;
			StartDelayElapsed = 0.f;
		}
		else
		{
			StartDelayElapsed += DeltaTime;
			if (StartDelayElapsed >= StartDelaySeconds)
			{
				BeginSortingInternal(false);
			}
		}
		break;

	case ERunState::Sorting:
		TickSorting(DeltaTime);
		if (!bStartedByTestControl && bResetIfPlayerLeavesMidSort && !bPlayerPresent)
		{
			PlayerLeftElapsed += DeltaTime;
			if (PlayerLeftElapsed >= ResetDelaySeconds)
			{
				BeginResetInternal();
			}
		}
		break;

	case ERunState::FinishingMove:
		TickFinishingMove(DeltaTime);
		if (!bStartedByTestControl && bResetIfPlayerLeavesMidSort && !bPlayerPresent)
		{
			PlayerLeftElapsed += DeltaTime;
			if (PlayerLeftElapsed >= ResetDelaySeconds)
			{
				BeginResetInternal();
			}
		}
		break;

	case ERunState::Converging:
		TickConverging(DeltaTime);
		if (!bStartedByTestControl && bResetIfPlayerLeavesMidSort && !bPlayerPresent)
		{
			PlayerLeftElapsed += DeltaTime;
			if (PlayerLeftElapsed >= ResetDelaySeconds)
			{
				BeginResetInternal();
			}
		}
		break;

	case ERunState::Completed:
		if (!bStartedByTestControl && !bPlayerPresent)
		{
			PlayerLeftElapsed += DeltaTime;
			if (PlayerLeftElapsed >= ResetDelaySeconds)
			{
				BeginResetInternal();
			}
		}
		break;

	case ERunState::Resetting:
		TickResetting(DeltaTime);
		break;
	}
}

void ASortingPlatforms::TickSorting(float DeltaTime)
{
	MoveElapsed += DeltaTime;
	StepElapsed += DeltaTime;

	// 이전 프레임 초과분(Overflow)을 다음 스텝에 그대로 이월해 총 정렬 시간 오차 누적을 방지
	while (SortSteps.IsValidIndex(CurrentStepIndex))
	{
		const FSortStep& CurStep = SortSteps[CurrentStepIndex];
		float StepDuration = FMath::Max(CompareDelay, 0.01f) / FMath::Max(ActiveSortSpeedScale, KINDA_SMALL_NUMBER);
		if (PlannedStepDurations.IsValidIndex(CurrentStepIndex))
		{
			StepDuration = PlannedStepDurations[CurrentStepIndex];
		}
		else if (CurStep.Type == EStepType::Swap)
		{
			const float SpreadW = GetOpenSpreadWeightAtTime(MoveElapsed);
			const FVector PosA = GetSlotLivePosition(CurStep.SlotA, MoveElapsed, SpreadW);
			const FVector PosB = GetSlotLivePosition(CurStep.SlotB, MoveElapsed, SpreadW);
			const float BaseSwapDur = FMath::Clamp(
				FVector::Dist(PosA, PosB) / FMath::Max(SwapMoveSpeed, 50.f),
				MinSwapDuration,
				FMath::Max(MinSwapDuration, MaxSwapDuration));
			StepDuration = BaseSwapDur / FMath::Max(ActiveSortSpeedScale, KINDA_SMALL_NUMBER);
		}

		if (StepElapsed < StepDuration)
		{
			break;
		}

		if (CurStep.Type == EStepType::Swap)
		{
			DeactivateAllSwapTrails();
			if (SlotToPlatform.IsValidIndex(CurStep.SlotA) && SlotToPlatform.IsValidIndex(CurStep.SlotB))
			{
				SlotToPlatform.Swap(CurStep.SlotA, CurStep.SlotB);
				if (SwapSound)
				{
					UGameplayStatics::PlaySoundAtLocation(this, SwapSound, GetActorLocation());
				}
			}
		}

		StepElapsed -= StepDuration;
		++CurrentStepIndex;
		bSwapStepInitialized = false;
	}

	const float SpreadWeight = GetCurrentOpenSpreadWeight();

	// 모든 정렬 스텝이 이미 끝났는지 확인
	if (!SortSteps.IsValidIndex(CurrentStepIndex))
	{
		DeactivateAllSwapTrails();
		if (bSyncElevationWithSortCompletion && TotalSortDuration > KINDA_SMALL_NUMBER)
		{
			MoveElapsed = FMath::Max(MoveElapsed, TotalSortDuration);
			EnterConvergingOrFinish();
		}
		else if (AreAllSlotsAtTop(MoveElapsed))
		{
			EnterConvergingOrFinish();
		}
		else
		{
			ResetAllVisualStatesToIdle();
			State = ERunState::FinishingMove;
		}
		return;
	}

	const FSortStep& Step = SortSteps[CurrentStepIndex];
	const int32 N = SlotToPlatform.Num();

	// 프레임당 각 발판의 최종 시각 상태를 1회만 계산 (Idle <-> Active 깜빡임/중복 호출 방지)
	TArray<bool> PlatActive;
	TArray<FLinearColor> PlatColors;
	TArray<float> PlatIntensities;
	TArray<float> PlatPulses;
	PlatActive.Init(false, N);
	PlatColors.Init(IdleColor, N);
	PlatIntensities.Init(IdleOverlayIntensity, N);
	PlatPulses.Init(0.f, N);

	if (SlotToPlatform.IsValidIndex(Step.PivotSlot))
	{
		const int32 PivotPlat = SlotToPlatform[Step.PivotSlot];
		if (PlatActive.IsValidIndex(PivotPlat))
		{
			PlatActive[PivotPlat] = true;
			PlatColors[PivotPlat] = PivotColor;
			PlatIntensities[PivotPlat] = ActiveOverlayIntensity;
		}
	}

	if (Step.Type == EStepType::Compare)
	{
		DeactivateAllSwapTrails();

		// 모든 발판이 각 슬롯의 실시간 상승·확산(+수직 분산) 위치를 따라감
		for (int32 SlotIdx = 0; SlotIdx < N; ++SlotIdx)
		{
			SetPlatformLocalPosition(SlotToPlatform[SlotIdx], GetSlotLivePosition(SlotIdx, MoveElapsed, SpreadWeight));
		}

		const float CompareDuration = PlannedStepDurations.IsValidIndex(CurrentStepIndex)
			? PlannedStepDurations[CurrentStepIndex]
			: (FMath::Max(CompareDelay, 0.01f) / FMath::Max(ActiveSortSpeedScale, KINDA_SMALL_NUMBER));
		const float CompareAlpha = FMath::Clamp(StepElapsed / FMath::Max(CompareDuration, 0.01f), 0.f, 1.f);
		const float PulseAlpha = FMath::Sin(PI * CompareAlpha);
		const float CompareIntensity = ActiveOverlayIntensity * FMath::Lerp(1.0f, ComparePulseIntensityMultiplier, PulseAlpha);

		if (SlotToPlatform.IsValidIndex(Step.SlotA))
		{
			const int32 PlatA = SlotToPlatform[Step.SlotA];
			if (PlatActive.IsValidIndex(PlatA))
			{
				PlatActive[PlatA] = true;
				PlatColors[PlatA] = (Step.SlotA == Step.SelectionMinSlot) ? SelectionMinColor : CompareColor;
				PlatIntensities[PlatA] = CompareIntensity;
				PlatPulses[PlatA] = PulseAlpha;
			}
		}
		if (SlotToPlatform.IsValidIndex(Step.SlotB))
		{
			const int32 PlatB = SlotToPlatform[Step.SlotB];
			if (PlatActive.IsValidIndex(PlatB))
			{
				PlatActive[PlatB] = true;
				PlatColors[PlatB] = (Step.SlotB == Step.SelectionMinSlot) ? SelectionMinColor : CompareColor;
				PlatIntensities[PlatB] = CompareIntensity;
				PlatPulses[PlatB] = PulseAlpha;
			}
		}

		for (int32 PlatIdx = 0; PlatIdx < N; ++PlatIdx)
		{
			ApplyPlatformVisualState(PlatIdx, PlatActive[PlatIdx], PlatColors[PlatIdx], PlatIntensities[PlatIdx], PlatPulses[PlatIdx]);
		}
		return;
	}

	// EStepType::Swap — 속도 기반 수평 호 이동 + 동시 상승/확산/수직 분산 + NS_LightTrail 잔상
	if (!SlotToPlatform.IsValidIndex(Step.SlotA) || !SlotToPlatform.IsValidIndex(Step.SlotB))
	{
		DeactivateAllSwapTrails();
		++CurrentStepIndex;
		StepElapsed = 0.f;
		bSwapStepInitialized = false;
		return;
	}

	const int32 PlatformA = SlotToPlatform[Step.SlotA];
	const int32 PlatformB = SlotToPlatform[Step.SlotB];
	const FVector LivePosA = GetSlotLivePosition(Step.SlotA, MoveElapsed, SpreadWeight);
	const FVector LivePosB = GetSlotLivePosition(Step.SlotB, MoveElapsed, SpreadWeight);

	if (!bSwapStepInitialized)
	{
		if (PlannedStepDurations.IsValidIndex(CurrentStepIndex))
		{
			CurrentSwapDuration = PlannedStepDurations[CurrentStepIndex];
		}
		else
		{
			const float SwapDist = FVector::Dist(LivePosA, LivePosB);
			const float BaseSwapDur = FMath::Clamp(
				SwapDist / FMath::Max(SwapMoveSpeed, 50.f),
				MinSwapDuration,
				FMath::Max(MinSwapDuration, MaxSwapDuration));
			CurrentSwapDuration = BaseSwapDur / FMath::Max(ActiveSortSpeedScale, KINDA_SMALL_NUMBER);
		}
		bSwapStepInitialized = true;

		DeactivateAllSwapTrails();
		if (bUseSwapTrail)
		{
			SetPlatformTrailActive(PlatformA, true);
			SetPlatformTrailActive(PlatformB, true);
		}
	}
	else if (!bUseSwapTrail)
	{
		DeactivateAllSwapTrails();
	}

	// 교환에 참여하지 않는 나머지 발판들은 자기 슬롯 위치 계속 추종
	for (int32 SlotIdx = 0; SlotIdx < N; ++SlotIdx)
	{
		if (SlotIdx == Step.SlotA || SlotIdx == Step.SlotB)
		{
			continue;
		}
		SetPlatformLocalPosition(SlotToPlatform[SlotIdx], GetSlotLivePosition(SlotIdx, MoveElapsed, SpreadWeight));
	}

	const float RawAlpha = FMath::Clamp(StepElapsed / FMath::Max(CurrentSwapDuration, 0.01f), 0.f, 1.f);
	const float SmoothAlpha = FMath::SmoothStep(0.f, 1.f, RawAlpha);

	// 분산 모드에 맞춰 겹치지 않게 수평 우회 호 계산 (대각선 Back/Front는 해당 방향 바깥으로 우회해 중간 발판 충돌 방지)
	const FVector SideDir = GetRowSideDir();
	const float SinArc = FMath::Sin(PI * SmoothAlpha);
	FVector SideArcA = SideDir * (SinArc * SwapSideOffset);
	FVector SideArcB = -SideDir * (SinArc * SwapSideOffset);

	if (PerpendicularSpread > KINDA_SMALL_NUMBER && (SpreadMode == ESortSpreadMode::Back || SpreadMode == ESortSpreadMode::Front))
	{
		const float DirSign = (SpreadMode == ESortSpreadMode::Front) ? 1.f : -1.f;
		const bool bIsSkippingSlots = (FMath::Abs(Step.SlotA - Step.SlotB) > 1);
		if (bIsSkippingSlots)
		{
			// 중간 발판이 대각선 위에 놓여 있으므로 두 발판 모두 바깥쪽으로 서로 다른 반경으로 비켜 통과
			SideArcA = SideDir * (DirSign * SinArc * SwapSideOffset);
			SideArcB = SideDir * (DirSign * SinArc * SwapSideOffset * 2.2f);
		}
		else
		{
			SideArcA = FVector::ZeroVector;
			SideArcB = SideDir * (DirSign * SinArc * SwapSideOffset);
		}
	}

	const FVector PosForA = FMath::Lerp(LivePosA, LivePosB, SmoothAlpha) + SideArcA;
	const FVector PosForB = FMath::Lerp(LivePosB, LivePosA, SmoothAlpha) + SideArcB;

	SetPlatformLocalPosition(PlatformA, PosForA);
	SetPlatformLocalPosition(PlatformB, PosForB);

	if (PlatActive.IsValidIndex(PlatformA))
	{
		PlatActive[PlatformA] = true;
		PlatColors[PlatformA] = SwapColor;
		PlatIntensities[PlatformA] = ActiveOverlayIntensity;
	}
	if (PlatActive.IsValidIndex(PlatformB))
	{
		PlatActive[PlatformB] = true;
		PlatColors[PlatformB] = SwapColor;
		PlatIntensities[PlatformB] = ActiveOverlayIntensity;
	}

	for (int32 PlatIdx = 0; PlatIdx < N; ++PlatIdx)
	{
		ApplyPlatformVisualState(PlatIdx, PlatActive[PlatIdx], PlatColors[PlatIdx], PlatIntensities[PlatIdx], PlatPulses[PlatIdx]);
	}
}

void ASortingPlatforms::TickFinishingMove(float DeltaTime)
{
	MoveElapsed += DeltaTime;
	const float SpreadWeight = GetCurrentOpenSpreadWeight();

	for (int32 SlotIdx = 0; SlotIdx < SlotToPlatform.Num(); ++SlotIdx)
	{
		SetPlatformLocalPosition(SlotToPlatform[SlotIdx], GetSlotLivePosition(SlotIdx, MoveElapsed, SpreadWeight));
	}

	if (AreAllSlotsAtTop(MoveElapsed))
	{
		EnterConvergingOrFinish();
	}
}

void ASortingPlatforms::TickConverging(float DeltaTime)
{
	ConvergeElapsed += DeltaTime;
	const float RawAlpha = FMath::Clamp(ConvergeElapsed / FMath::Max(ConvergeDuration, 0.01f), 0.f, 1.f);
	const float SpreadWeight = ConvergeStartSpreadWeight * (1.f - FMath::SmoothStep(0.f, 1.f, RawAlpha));

	for (int32 SlotIdx = 0; SlotIdx < SlotToPlatform.Num(); ++SlotIdx)
	{
		SetPlatformLocalPosition(SlotToPlatform[SlotIdx], GetSlotLivePosition(SlotIdx, MoveElapsed, SpreadWeight));
	}

	if (RawAlpha >= 1.f)
	{
		FinishSortingAndExpansion();
	}
}

void ASortingPlatforms::TickResetting(float DeltaTime)
{
	ResetElapsed += DeltaTime;
	const float RawAlpha = FMath::Clamp(ResetElapsed / FMath::Max(ResetDuration, 0.01f), 0.f, 1.f);
	const float SmoothAlpha = FMath::SmoothStep(0.f, 1.f, RawAlpha);
	const FVector SideDir = GetRowSideDir();

	const int32 N = ResetStartPositions.Num();
	for (int32 PlatformIdx = 0; PlatformIdx < N; ++PlatformIdx)
	{
		const FVector& FromPos = ResetStartPositions[PlatformIdx];
		const FVector& ToPos = ResetEndPositions[PlatformIdx];

		FVector SideOffset = FVector::ZeroVector;
		if (FVector::DistSquared(FromPos, ToPos) > 100.f)
		{
			const float Sign = (PlatformIdx % 2 == 0) ? 1.f : -1.f;
			const float Mag = SwapSideOffset * (0.35f + 0.1f * static_cast<float>(PlatformIdx % 4));
			SideOffset = SideDir * (Sign * FMath::Sin(PI * SmoothAlpha) * Mag);
		}

		const FVector InterpPos = FMath::Lerp(FromPos, ToPos, SmoothAlpha) + SideOffset;
		SetPlatformLocalPosition(PlatformIdx, InterpPos);
	}

	if (RawAlpha >= 1.f)
	{
		SlotToPlatform = ResetTargetSlotToPlatform;
		for (int32 SlotIdx = 0; SlotIdx < SlotToPlatform.Num(); ++SlotIdx)
		{
			SetPlatformLocalPosition(SlotToPlatform[SlotIdx], SlotStartPositions[SlotIdx]);
		}

		State = ERunState::Idle;
		MoveElapsed = 0.f;
		PlayerLeftElapsed = 0.f;
		bStartedByTestControl = false;
		DeactivateAllSwapTrails();
		ResetAllVisualStatesToIdle();
		EndMoveSound();
		OnPlatformsReset();
	}
}

void ASortingPlatforms::TickInGameTestControls()
{
	if (!bEnableInGameTestControls)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (TestStartSortKey.IsValid() && PC->WasInputKeyJustPressed(TestStartSortKey))
		{
			TestStartSort();
		}
		else if (TestResetKey.IsValid() && PC->WasInputKeyJustPressed(TestResetKey))
		{
			TestResetAndShuffle();
		}
	}

	if (bShowTestControlHint && GEngine)
	{
		const uint64 MsgKey = static_cast<uint64>(GetUniqueID()) + 9001ULL;
		const FString HintText = FString::Printf(
			TEXT("[SortingPlatforms: %s] 상태: %s | 알고리즘: %s | [%s] 정렬 시작 | [%s] 초기화(랜덤)"),
			*GetName(),
			*GetStateDisplayName(),
			*GetAlgorithmDisplayName(),
			*TestStartSortKey.GetDisplayName().ToString(),
			*TestResetKey.GetDisplayName().ToString());
		GEngine->AddOnScreenDebugMessage(MsgKey, 0.f, FColor(255, 245, 160), HintText);
	}
}

bool ASortingPlatforms::IsPlayerOnAnyPlatform() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	if (!PlayerPawn)
	{
		return false;
	}

	// 1) 캐릭터가 현재 밟고 있는 MovementBase 직접 확인 (이동 중에도 안정적)
	if (const ACharacter* PlayerChar = Cast<ACharacter>(PlayerPawn))
	{
		if (const UObject* MoveBase = PlayerChar->GetMovementBaseObject())
		{
			for (const TObjectPtr<UStaticMeshComponent>& MeshComp : PlatformMeshes)
			{
				if (MoveBase == MeshComp.Get())
				{
					return true;
				}
			}
		}
	}

	// 2) 발판 상단 트리거 오버랩 보조 확인
	for (const TObjectPtr<UBoxComponent>& TriggerComp : PlatformTriggers)
	{
		if (IsValid(TriggerComp) && TriggerComp->IsOverlappingActor(PlayerPawn))
		{
			return true;
		}
	}

	return false;
}

FString ASortingPlatforms::GetStateDisplayName() const
{
	switch (State)
	{
	case ERunState::Idle:          return TEXT("대기(Idle)");
	case ERunState::StartDelay:    return TEXT("시작 대기");
	case ERunState::Sorting:       return FString::Printf(TEXT("정렬 중 (%d/%d)"), CurrentStepIndex + 1, SortSteps.Num());
	case ERunState::FinishingMove: return TEXT("최종 고도 상승 중");
	case ERunState::Converging:    return TEXT("직선 배열 합류 중");
	case ERunState::Completed:     return TEXT("완료(Completed)");
	case ERunState::Resetting:     return TEXT("랜덤 초기화 중");
	default:                       return TEXT("Unknown");
	}
}

FString ASortingPlatforms::GetAlgorithmDisplayName() const
{
	switch (AlgorithmType)
	{
	case ESortAlgorithmType::Bubble:    return TEXT("버블 정렬");
	case ESortAlgorithmType::Selection: return TEXT("선택 정렬");
	case ESortAlgorithmType::Insertion: return TEXT("삽입 정렬");
	case ESortAlgorithmType::Quick:     return TEXT("퀵 정렬");
	default:                            return TEXT("Unknown");
	}
}
