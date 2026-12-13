// PrimNavigator.cpp

#include "PrimNavigator.h"

#include "Algo/Reverse.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

APrimNavigator::APrimNavigator()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderFinder.Succeeded())
	{
		CachedCylinderMesh = CylinderFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInterface* DefaultMat = BasicMatFinder.Succeeded() ? BasicMatFinder.Object.Get() : nullptr;

	// 발판 메시: 지름 180cm, 두께 12cm 원판
	PadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PadMesh"));
	PadMesh->SetupAttachment(SceneRoot);
	PadMesh->SetRelativeLocation(FVector(0.f, 0.f, 6.f));
	PadMesh->SetRelativeScale3D(FVector(1.8f, 1.8f, 0.12f));
	PadMesh->SetCollisionProfileName(TEXT("BlockAll"));
	if (CachedCylinderMesh)
	{
		PadMesh->SetStaticMesh(CachedCylinderMesh);
	}
	if (DefaultMat)
	{
		PadMaterial = DefaultMat;
		BeamMaterial = DefaultMat;
	}

	// 발판 위 트리거: Pawn만 Overlap, 빔 채널은 무시해 기존 조준/발사에 간섭 없음
	TriggerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerVolume"));
	TriggerVolume->SetupAttachment(SceneRoot);
	TriggerVolume->SetRelativeLocation(FVector(0.f, 0.f, 95.f));
	TriggerVolume->SetBoxExtent(FVector(95.f, 95.f, 90.f));
	TriggerVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerVolume->SetCollisionObjectType(ECC_WorldDynamic);
	TriggerVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TriggerVolume->SetCollisionResponseToChannel(BeamTraceChannel, ECR_Ignore);
	TriggerVolume->SetGenerateOverlapEvents(true);

	// 유도용 부유 빛 구체
	IdleOrbMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("IdleOrbMesh"));
	IdleOrbMesh->SetupAttachment(SceneRoot);
	IdleOrbMesh->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
	IdleOrbMesh->SetRelativeScale3D(FVector(0.28f));
	IdleOrbMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	IdleOrbMesh->SetCastShadow(false);
	if (SphereFinder.Succeeded())
	{
		IdleOrbMesh->SetStaticMesh(SphereFinder.Object);
	}

	IdleGlow = CreateDefaultSubobject<UPointLightComponent>(TEXT("IdleGlow"));
	IdleGlow->SetupAttachment(IdleOrbMesh);
	IdleGlow->SetLightColor(FLinearColor(1.f, 1.f, 1.f));
	IdleGlow->SetIntensity(3500.f);
	IdleGlow->SetAttenuationRadius(320.f);
	IdleGlow->SetCastShadows(false);

	// 3D 안내 문구
	PromptText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("PromptText"));
	PromptText->SetupAttachment(SceneRoot);
	PromptText->SetRelativeLocation(FVector(0.f, 0.f, 145.f));
	PromptText->SetHorizontalAlignment(EHTA_Center);
	PromptText->SetVerticalAlignment(EVRTA_TextCenter);
	PromptText->SetWorldSize(24.f);
	PromptText->SetText(FText::FromString(TEXT("STEP HERE FOR OPTIMAL ROUTE")));
	PromptText->SetTextRenderColor(FColor(255, 250, 200));

	// 탐색 선 끝을 따라다니는 소형 스캐너 구체
	ScannerOrbMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScannerOrbMesh"));
	ScannerOrbMesh->SetupAttachment(SceneRoot);
	ScannerOrbMesh->SetRelativeScale3D(FVector(0.16f));
	ScannerOrbMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ScannerOrbMesh->SetCastShadow(false);
	ScannerOrbMesh->SetVisibility(false);
	if (SphereFinder.Succeeded())
	{
		ScannerOrbMesh->SetStaticMesh(SphereFinder.Object);
	}

	ScannerTrail = CreateDefaultSubobject<UNiagaraComponent>(TEXT("ScannerTrail"));
	ScannerTrail->SetupAttachment(ScannerOrbMesh);
	ScannerTrail->bAutoActivate = false;
}

void APrimNavigator::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (TriggerVolume)
	{
		TriggerVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
		TriggerVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		TriggerVolume->SetCollisionResponseToChannel(BeamTraceChannel, ECR_Ignore);
	}

	if (PromptText)
	{
		PromptText->SetVisibility(bShowPromptText);
	}

	if (PadMaterial && PadMesh)
	{
		PadMesh->SetMaterial(0, PadMaterial);
	}
	if (BeamMaterial && IdleOrbMesh)
	{
		IdleOrbMesh->SetMaterial(0, BeamMaterial);
	}

#if WITH_EDITOR
	if (bPreviewNodesInEditor && GetWorld() && !GetWorld()->IsGameWorld())
	{
		TArray<FVector> Nodes;
		int32 EndIdx = INDEX_NONE;
		CollectNavigationNodes(Nodes, EndIdx);

		const FVector StartPos = GetStartWorldPosition();
		const FVector EndPos = GetEndWorldPosition();
		FBox PreviewBox(ForceInit);
		PreviewBox += StartPos;
		PreviewBox += EndPos;
		PreviewBox = PreviewBox.ExpandBy(SearchPadding);

		DrawDebugBox(GetWorld(), PreviewBox.GetCenter(), PreviewBox.GetExtent(), FColor::Cyan, false, 3.0f, 0, 2.f);
		for (int32 i = 0; i < Nodes.Num(); ++i)
		{
			const FColor DotColor = (i == 0) ? FColor::Green : (i == EndIdx ? FColor::Yellow : FColor::White);
			DrawDebugSphere(GetWorld(), Nodes[i], 18.f, 8, DotColor, false, 3.0f, 0, 2.f);
		}
	}
#endif
}

void APrimNavigator::BeginPlay()
{
	Super::BeginPlay();

	if (TriggerVolume)
	{
		TriggerVolume->OnComponentBeginOverlap.AddDynamic(this, &APrimNavigator::OnTriggerBeginOverlap);
	}

	if (PadMesh)
	{
		if (PadMaterial)
		{
			PadMesh->SetMaterial(0, PadMaterial);
		}
		PadMID = PadMesh->CreateDynamicMaterialInstance(0);
		if (PadMID)
		{
			PadMID->SetVectorParameterValue(ColorParamName, SearchingColor * 1.2f);
		}
	}

	if (IdleOrbMesh)
	{
		if (BeamMaterial)
		{
			IdleOrbMesh->SetMaterial(0, BeamMaterial);
		}
		IdleOrbMID = IdleOrbMesh->CreateDynamicMaterialInstance(0);
		if (IdleOrbMID)
		{
			IdleOrbMID->SetVectorParameterValue(ColorParamName, SearchingColor * SearchingEmissiveIntensity);
		}
	}

	if (ScannerOrbMesh)
	{
		if (BeamMaterial)
		{
			ScannerOrbMesh->SetMaterial(0, BeamMaterial);
		}
		ScannerOrbMID = ScannerOrbMesh->CreateDynamicMaterialInstance(0);
		if (ScannerOrbMID)
		{
			ScannerOrbMID->SetVectorParameterValue(ColorParamName, SearchingColor * SearchingEmissiveIntensity);
		}
		ScannerOrbMesh->SetVisibility(false);
	}

	ResetIdleOrbAppearance(true);
}

void APrimNavigator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (TriggerVolume)
	{
		TriggerVolume->OnComponentBeginOverlap.RemoveDynamic(this, &APrimNavigator::OnTriggerBeginOverlap);
	}
	Super::EndPlay(EndPlayReason);
}

void APrimNavigator::OnTriggerBeginOverlap(
	UPrimitiveComponent* OverlappedComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!OtherActor || OtherActor == this)
	{
		return;
	}

	const APawn* Pawn = Cast<APawn>(OtherActor);
	if (!Pawn)
	{
		return;
	}

	if (bTriggerOnlyPlayerCharacter)
	{
		if (!Cast<ACharacter>(OtherActor) || !Pawn->IsPlayerControlled())
		{
			return;
		}
	}

	if (NavState != ENavState::Idle && NavState != ENavState::Completed)
	{
		return;
	}

	if (bOneShot && bHasActivatedOnce)
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (World && bHasActivatedOnce)
	{
		if (World->GetTimeSeconds() - LastCompletedTime < RetriggerCooldown)
		{
			return;
		}
	}

	StartNavigation();
}

void APrimNavigator::StartNavigation()
{
	ClearNavigation();

	int32 EndNodeIdx = INDEX_NONE;
	CollectNavigationNodes(CachedNodes, EndNodeIdx);

	if (CachedNodes.Num() < 2 || EndNodeIdx == INDEX_NONE)
	{
		return;
	}

	BuildPrimSteps(CachedNodes, EndNodeIdx);
	if (PlannedSteps.Num() == 0)
	{
		return;
	}

	bHasActivatedOnce = true;
	ResetIdleOrbAppearance(false);
	if (PadMID)
	{
		PadMID->SetVectorParameterValue(ColorParamName, SearchingColor * SearchingEmissiveIntensity);
	}

	SpawnOneShotFX(TriggerBurstFX, GetStartWorldPosition());

	if (ScannerTrail && ScannerTrail->IsActive())
	{
		ScannerTrail->DeactivateImmediate();
	}
	if (ScannerOrbMesh)
	{
		ScannerOrbMesh->SetWorldLocation(CachedNodes[0], false, nullptr, ETeleportType::TeleportPhysics);
		ScannerOrbMesh->SetVisibility(true);
		if (ScannerOrbMID)
		{
			ScannerOrbMID->SetVectorParameterValue(ColorParamName, SearchingColor * SearchingEmissiveIntensity);
		}
	}
	if (ScannerTrail && ScannerTrailFX)
	{
		ScannerTrail->SetAsset(ScannerTrailFX);
		ScannerTrail->Activate(true);
	}

	NavState = ENavState::Searching;
	NextSearchStepIndex = 0;
	NextHighlightOrderIndex = 0;
	NextVanishOrderIndex = 0;
	StepTimer = 0.f;
	HighlightTimer = 0.f;
	PhaseTimer = 0.f;
	VanishTimer = 0.f;

	OnNavigationStarted(CachedNodes.Num());

	// 첫 간선은 밟자마자 즉시 출발
	AdvanceSearchStep();
}

void APrimNavigator::ClearNavigation()
{
	for (FBeamVisual& Beam : BeamPool)
	{
		if (Beam.Mesh)
		{
			Beam.Mesh->SetVisibility(false);
		}
		Beam.bOnFinalPath = false;
		Beam.bHighlightTriggered = false;
		Beam.bSideBranchFadeFinished = false;
		Beam.bVanishTriggered = false;
		Beam.bVanishBurstSpawned = false;
		Beam.GrowElapsed = 0.f;
		Beam.ColorBlendElapsed = 0.f;
		Beam.VanishElapsed = 0.f;
		Beam.CurrentRadiusScale = 1.f;
	}

	ActiveBeamCount = 0;
	CachedNodes.Reset();
	PlannedSteps.Reset();
	FinalPathStepIndices.Reset();

	if (ScannerTrail && ScannerTrail->IsActive())
	{
		ScannerTrail->DeactivateImmediate();
	}
	if (ScannerOrbMesh)
	{
		ScannerOrbMesh->SetVisibility(false);
	}

	NavState = ENavState::Idle;
	ResetIdleOrbAppearance(!(bOneShot && bHasActivatedOnce));
	if (PadMID)
	{
		PadMID->SetVectorParameterValue(ColorParamName, SearchingColor * 1.2f);
	}
}

void APrimNavigator::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (NavState == ENavState::Idle)
	{
		UpdateIdleVisuals(DeltaTime);
		return;
	}

	if (NavState == ENavState::Searching)
	{
		StepTimer += DeltaTime;
		while (NavState == ENavState::Searching && StepTimer >= StepInterval)
		{
			StepTimer -= StepInterval;
			AdvanceSearchStep();
		}
	}
	else if (NavState == ENavState::Highlighting)
	{
		HighlightTimer += DeltaTime;
		while (NavState == ENavState::Highlighting && HighlightTimer >= HighlightStepInterval)
		{
			HighlightTimer -= HighlightStepInterval;
			AdvanceHighlightStep();
		}
	}
	else if (NavState == ENavState::WaitingSideBranchFade)
	{
		PhaseTimer += DeltaTime;
		if (PhaseTimer >= SideBranchFadeDelay)
		{
			if (SideBranchFadeDuration <= KINDA_SMALL_NUMBER)
			{
				UpdateBeams(DeltaTime);
				BeginSideBranchFade();
				return;
			}
			NavState = ENavState::FadingSideBranches;
			PhaseTimer = 0.f;
		}
	}
	else if (NavState == ENavState::FadingSideBranches)
	{
		PhaseTimer += DeltaTime;
		if (SideBranchFadeDuration <= KINDA_SMALL_NUMBER || PhaseTimer >= SideBranchFadeDuration)
		{
			UpdateBeams(DeltaTime);
			BeginHoldingOrComplete();
			return;
		}
	}
	else if (NavState == ENavState::HoldingPath)
	{
		PhaseTimer += DeltaTime;
		if (PhaseTimer >= PathHoldDuration)
		{
			BeginVanishPhase();
			return;
		}
	}
	else if (NavState == ENavState::VanishingPath)
	{
		if (PathVanishMode == EPrimPathVanishMode::SequentialPop)
		{
			VanishTimer += DeltaTime;
			while (NextVanishOrderIndex < FinalPathStepIndices.Num() && VanishTimer >= PathVanishStepInterval)
			{
				VanishTimer -= PathVanishStepInterval;
				AdvanceVanishStep();
			}
		}

		UpdateBeams(DeltaTime);

		bool bAllVanished = (NextVanishOrderIndex >= FinalPathStepIndices.Num()) || (PathVanishMode == EPrimPathVanishMode::SimultaneousPop);
		if (bAllVanished)
		{
			for (const int32 BeamIdx : FinalPathStepIndices)
			{
				if (BeamIdx >= 0 && BeamIdx < ActiveBeamCount)
				{
					const FBeamVisual& Beam = BeamPool[BeamIdx];
					const bool bDone = Beam.bVanishTriggered && (PathVanishDuration <= KINDA_SMALL_NUMBER || Beam.VanishElapsed >= PathVanishDuration);
					if (!bDone)
					{
						bAllVanished = false;
						break;
					}
				}
			}
		}

		if (bAllVanished)
		{
			ClearNavigation();
			LastCompletedTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		}
		return;
	}

	UpdateBeams(DeltaTime);
}

void APrimNavigator::UpdateIdleVisuals(float DeltaTime)
{
	if (!IdleOrbMesh || !IdleOrbMesh->IsVisible())
	{
		return;
	}

	IdlePulseTime += DeltaTime;
	const float BobZ = 90.f + FMath::Sin(IdlePulseTime * 2.5f) * 8.f;
	IdleOrbMesh->SetRelativeLocation(FVector(0.f, 0.f, BobZ));

	const float Pulse01 = 0.5f + 0.5f * FMath::Sin(IdlePulseTime * 4.0f);
	if (IdleGlow)
	{
		IdleGlow->SetIntensity(FMath::Lerp(1500.f, 4500.f, Pulse01));
	}
	if (IdleOrbMID)
	{
		IdleOrbMID->SetVectorParameterValue(
			ColorParamName,
			SearchingColor * FMath::Lerp(1.0f, SearchingEmissiveIntensity, Pulse01));
	}
}

void APrimNavigator::ResetIdleOrbAppearance(bool bVisible)
{
	if (IdleOrbMesh)
	{
		IdleOrbMesh->SetVisibility(bVisible);
	}
	if (IdleGlow)
	{
		IdleGlow->SetVisibility(bVisible);
	}
}

FVector APrimNavigator::GetStartWorldPosition() const
{
	return GetActorLocation() + FVector(0.f, 0.f, StartNodeZOffset);
}

FVector APrimNavigator::GetEndWorldPosition() const
{
	if (IsValid(TargetEndActor))
	{
		FVector Origin = TargetEndActor->GetActorLocation();
		FVector Extent = FVector::ZeroVector;
		TargetEndActor->GetActorBounds(false, Origin, Extent);
		return FVector(Origin.X, Origin.Y, Origin.Z + Extent.Z + NodeTopZOffset);
	}
	return GetActorTransform().TransformPosition(EndPointOffset);
}

void APrimNavigator::CollectNavigationNodes(TArray<FVector>& OutNodes, int32& OutEndNodeIndex) const
{
	OutNodes.Reset();
	OutEndNodeIndex = INDEX_NONE;

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector StartPos = GetStartWorldPosition();
	const FVector EndPos = GetEndWorldPosition();
	OutNodes.Add(StartPos);

	const FVector2D RouteDelta2D(EndPos.X - StartPos.X, EndPos.Y - StartPos.Y);
	const FVector2D RouteDir2D = RouteDelta2D.GetSafeNormal();
	const bool bHasRouteDir2D = !RouteDir2D.IsNearlyZero();

	FBox SearchBox(ForceInit);
	SearchBox += StartPos;
	SearchBox += EndPos;
	SearchBox = SearchBox.ExpandBy(SearchPadding);

	const float MinSpacingSq = FMath::Square(MinNodeSpacing);

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (OutNodes.Num() >= MaxCollectedNodes - 1)
		{
			break;
		}

		const AActor* Actor = *It;
		if (!IsValid(Actor) || Actor == this || Actor == TargetEndActor.Get() || Actor->IsHidden())
		{
			continue;
		}
		if (Actor->IsA<APawn>() || Actor->IsA<APrimNavigator>())
		{
			continue;
		}
		if (!IgnoreTag.IsNone() && Actor->ActorHasTag(IgnoreTag))
		{
			continue;
		}
		if (!RequiredTag.IsNone() && !Actor->ActorHasTag(RequiredTag))
		{
			continue;
		}

		const UStaticMeshComponent* MeshComp = Actor->FindComponentByClass<UStaticMeshComponent>();
		if (!MeshComp || !MeshComp->GetStaticMesh() || !MeshComp->IsVisible())
		{
			continue;
		}

		FVector Origin = FVector::ZeroVector;
		FVector Extent = FVector::ZeroVector;
		Actor->GetActorBounds(false, Origin, Extent);

		const float MaxAxis = Extent.GetMax();
		if (MaxAxis < MinNodeExtent || MaxAxis > MaxNodeExtent)
		{
			continue;
		}
		if (!SearchBox.IsInside(Origin))
		{
			continue;
		}

		// 시작 발판을 받치고 있는 바로 아래 바닥 메시는 제외
		if (bExcludeFloorUnderPad && Origin.Z < StartPos.Z)
		{
			const bool bUnderPadXY =
				FMath::Abs(StartPos.X - Origin.X) <= Extent.X &&
				FMath::Abs(StartPos.Y - Origin.Y) <= Extent.Y;
			if (bUnderPadXY)
			{
				continue;
			}
		}

		const FVector Candidate(Origin.X, Origin.Y, Origin.Z + Extent.Z + NodeTopZOffset);

		// 시작점→끝점 수평(2D) 진행 방향 기준으로 뒤쪽에 위치한 오브젝트는 제외
		if (bExcludeBehindStart)
		{
			if (bHasRouteDir2D)
			{
				const FVector2D ToCand2D(Candidate.X - StartPos.X, Candidate.Y - StartPos.Y);
				if (FVector2D::DotProduct(ToCand2D, RouteDir2D) <= 0.f)
				{
					continue;
				}
			}
			else if (Candidate.Z < StartPos.Z)
			{
				continue;
			}
		}

		if (FVector::DistSquared(Candidate, EndPos) < MinSpacingSq)
		{
			continue;
		}

		bool bTooClose = false;
		for (const FVector& Existing : OutNodes)
		{
			if (FVector::DistSquared(Candidate, Existing) < MinSpacingSq)
			{
				bTooClose = true;
				break;
			}
		}
		if (bTooClose)
		{
			continue;
		}

		OutNodes.Add(Candidate);
	}

	OutNodes.Add(EndPos);
	OutEndNodeIndex = OutNodes.Num() - 1;
}

void APrimNavigator::BuildPrimSteps(const TArray<FVector>& Nodes, int32 EndNodeIndex)
{
	PlannedSteps.Reset();
	FinalPathStepIndices.Reset();

	const int32 N = Nodes.Num();
	if (N < 2 || EndNodeIndex < 0 || EndNodeIndex >= N)
	{
		return;
	}

	TArray<bool> InTree;
	InTree.Init(false, N);

	TArray<float> BestDistSq;
	BestDistSq.Init(BIG_NUMBER, N);

	TArray<int32> Parent;
	Parent.Init(INDEX_NONE, N);

	TArray<int32> NodeToStepIndex;
	NodeToStepIndex.Init(INDEX_NONE, N);

	InTree[0] = true;
	for (int32 i = 1; i < N; ++i)
	{
		BestDistSq[i] = FVector::DistSquared(Nodes[0], Nodes[i]);
		Parent[i] = 0;
	}

	for (int32 Iter = 1; Iter < N; ++Iter)
	{
		int32 BestU = INDEX_NONE;
		float MinDistSq = BIG_NUMBER;

		for (int32 u = 1; u < N; ++u)
		{
			if (!InTree[u] && BestDistSq[u] < MinDistSq)
			{
				MinDistSq = BestDistSq[u];
				BestU = u;
			}
		}

		if (BestU == INDEX_NONE || Parent[BestU] == INDEX_NONE)
		{
			break;
		}

		InTree[BestU] = true;
		const int32 StepIdx = PlannedSteps.Add({ Parent[BestU], BestU, false });
		NodeToStepIndex[BestU] = StepIdx;

		if (CompletionMode == EPrimCompletionMode::StopAtEnd && BestU == EndNodeIndex)
		{
			break;
		}

		for (int32 v = 1; v < N; ++v)
		{
			if (!InTree[v])
			{
				const float DistSq = FVector::DistSquared(Nodes[BestU], Nodes[v]);
				if (DistSq < BestDistSq[v])
				{
					BestDistSq[v] = DistSq;
					Parent[v] = BestU;
				}
			}
		}
	}

	// MST에서 시작(0) -> 끝(EndNodeIndex) 유일 경로 역추적
	if (InTree[EndNodeIndex])
	{
		int32 Curr = EndNodeIndex;
		while (Curr != 0 && Curr != INDEX_NONE)
		{
			const int32 StepIdx = NodeToStepIndex[Curr];
			if (StepIdx == INDEX_NONE)
			{
				break;
			}
			PlannedSteps[StepIdx].bOnFinalPath = true;
			FinalPathStepIndices.Add(StepIdx);
			Curr = Parent[Curr];
		}
		Algo::Reverse(FinalPathStepIndices);
	}
}

void APrimNavigator::AdvanceSearchStep()
{
	if (NextSearchStepIndex >= PlannedSteps.Num())
	{
		NavState = ENavState::Highlighting;
		HighlightTimer = 0.f;
		NextHighlightOrderIndex = 0;

		if (ScannerTrail && ScannerTrail->IsActive())
		{
			ScannerTrail->Deactivate();
		}
		if (ScannerOrbMesh)
		{
			ScannerOrbMesh->SetVisibility(false);
		}

		if (FinalPathStepIndices.Num() > 0)
		{
			AdvanceHighlightStep();
		}
		else
		{
			NavState = ENavState::Completed;
			LastCompletedTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
			OnNavigationCompleted(PlannedSteps.Num(), 0);
		}
		return;
	}

	const FPrimEdgeStep& Step = PlannedSteps[NextSearchStepIndex];
	FBeamVisual& Beam = AcquireBeamVisual(ActiveBeamCount++);
	Beam.Start = CachedNodes[Step.FromNode];
	Beam.End = CachedNodes[Step.ToNode];
	Beam.GrowElapsed = 0.f;
	Beam.bOnFinalPath = Step.bOnFinalPath;
	Beam.bHighlightTriggered = false;
	Beam.bSideBranchFadeFinished = false;
	Beam.bVanishTriggered = false;
	Beam.bVanishBurstSpawned = false;
	Beam.ColorBlendElapsed = 0.f;
	Beam.VanishElapsed = 0.f;
	Beam.CurrentRadiusScale = 1.f;

	ApplyBeamColor(Beam, SearchingColor, SearchingEmissiveIntensity);

	if (BeamGrowDuration <= KINDA_SMALL_NUMBER)
	{
		ApplyBeamTransform(Beam.Mesh, Beam.Start, Beam.End, BeamRadius);
		if (ScannerOrbMesh)
		{
			ScannerOrbMesh->SetWorldLocation(Beam.End);
		}
	}
	else
	{
		ApplyBeamTransform(Beam.Mesh, Beam.Start, Beam.Start, BeamRadius);
	}

	++NextSearchStepIndex;
}

void APrimNavigator::AdvanceHighlightStep()
{
	if (NextHighlightOrderIndex >= FinalPathStepIndices.Num())
	{
		if (PadMID)
		{
			PadMID->SetVectorParameterValue(ColorParamName, PathFoundColor * PathEmissiveIntensity);
		}
		SpawnOneShotFX(FinishBurstFX, GetEndWorldPosition());
		OnNavigationCompleted(PlannedSteps.Num(), FinalPathStepIndices.Num());
		BeginSideBranchPhase();
		return;
	}

	const int32 BeamIdx = FinalPathStepIndices[NextHighlightOrderIndex];
	if (BeamIdx >= 0 && BeamIdx < ActiveBeamCount)
	{
		BeamPool[BeamIdx].bHighlightTriggered = true;
		BeamPool[BeamIdx].ColorBlendElapsed = 0.f;
	}

	++NextHighlightOrderIndex;
}

void APrimNavigator::BeginSideBranchPhase()
{
	if (SideBranchMode == EPrimSideBranchMode::KeepFull)
	{
		BeginHoldingOrComplete();
		return;
	}

	if (SideBranchFadeDelay > KINDA_SMALL_NUMBER)
	{
		NavState = ENavState::WaitingSideBranchFade;
		PhaseTimer = 0.f;
		return;
	}

	BeginSideBranchFade();
}

void APrimNavigator::BeginSideBranchFade()
{
	NavState = ENavState::FadingSideBranches;
	PhaseTimer = 0.f;

	if (SideBranchFadeDuration <= KINDA_SMALL_NUMBER)
	{
		UpdateBeams(0.f);
		BeginHoldingOrComplete();
	}
}

void APrimNavigator::BeginHoldingOrComplete()
{
	if (PathHoldDuration <= KINDA_SMALL_NUMBER)
	{
		NavState = ENavState::Completed;
		LastCompletedTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		return;
	}

	NavState = ENavState::HoldingPath;
	PhaseTimer = 0.f;
}

void APrimNavigator::BeginVanishPhase()
{
	if (PathVanishMode == EPrimPathVanishMode::Instant || FinalPathStepIndices.Num() == 0)
	{
		ClearNavigation();
		LastCompletedTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		return;
	}

	NavState = ENavState::VanishingPath;
	VanishTimer = 0.f;
	NextVanishOrderIndex = 0;

	if (PathVanishMode == EPrimPathVanishMode::SimultaneousPop)
	{
		for (const int32 BeamIdx : FinalPathStepIndices)
		{
			if (BeamIdx >= 0 && BeamIdx < ActiveBeamCount)
			{
				BeamPool[BeamIdx].bVanishTriggered = true;
				BeamPool[BeamIdx].bVanishBurstSpawned = false;
				BeamPool[BeamIdx].VanishElapsed = 0.f;
			}
		}
		NextVanishOrderIndex = FinalPathStepIndices.Num();
	}
	else
	{
		AdvanceVanishStep();
	}
}

void APrimNavigator::AdvanceVanishStep()
{
	if (NextVanishOrderIndex >= FinalPathStepIndices.Num())
	{
		return;
	}

	const int32 OrderIdx = (PathVanishOrder == EPrimPathVanishOrder::EndToStart)
		? (FinalPathStepIndices.Num() - 1 - NextVanishOrderIndex)
		: NextVanishOrderIndex;

	const int32 BeamIdx = FinalPathStepIndices[OrderIdx];
	if (BeamIdx >= 0 && BeamIdx < ActiveBeamCount)
	{
		BeamPool[BeamIdx].bVanishTriggered = true;
		BeamPool[BeamIdx].bVanishBurstSpawned = false;
		BeamPool[BeamIdx].VanishElapsed = 0.f;
	}

	++NextVanishOrderIndex;
}

void APrimNavigator::UpdateBeams(float DeltaTime)
{
	for (int32 i = 0; i < ActiveBeamCount; ++i)
	{
		FBeamVisual& Beam = BeamPool[i];
		if (!Beam.Mesh)
		{
			continue;
		}

		// 1) 간선 길이 성장 애니메이션
		if (BeamGrowDuration > KINDA_SMALL_NUMBER && Beam.GrowElapsed < BeamGrowDuration)
		{
			Beam.GrowElapsed = FMath::Min(Beam.GrowElapsed + DeltaTime, BeamGrowDuration);
			const float Alpha = FMath::InterpEaseOut(0.f, 1.f, Beam.GrowElapsed / BeamGrowDuration, 2.f);
			const FVector Tip = FMath::Lerp(Beam.Start, Beam.End, Alpha);
			ApplyBeamTransform(Beam.Mesh, Beam.Start, Tip, BeamRadius * Beam.CurrentRadiusScale);

			if (NavState == ENavState::Searching && i == ActiveBeamCount - 1 && ScannerOrbMesh)
			{
				ScannerOrbMesh->SetWorldLocation(Tip);
			}
		}

		// 2) 최종 경로 소멸: 살짝 팽창+플래시 -> 노드 꼭짓점 약한 폭발 -> 수축 소멸
		if (Beam.bVanishTriggered)
		{
			if (PathVanishDuration <= KINDA_SMALL_NUMBER)
			{
				if (!Beam.bVanishBurstSpawned)
				{
					Beam.bVanishBurstSpawned = true;
					SpawnOneShotFX(PathVanishBurstFX, Beam.End, PathVanishBurstScale);
				}
				Beam.Mesh->SetVisibility(false);
				continue;
			}

			if (Beam.VanishElapsed < PathVanishDuration)
			{
				Beam.VanishElapsed = FMath::Min(Beam.VanishElapsed + DeltaTime, PathVanishDuration);
				const float Alpha = FMath::Clamp(Beam.VanishElapsed / PathVanishDuration, 0.f, 1.f);
				constexpr float ExpandPeakAlpha = 0.35f;

				if (Alpha < ExpandPeakAlpha)
				{
					const float SubAlpha = FMath::InterpEaseOut(0.f, 1.f, Alpha / ExpandPeakAlpha, 2.f);
					Beam.CurrentRadiusScale = PathBeamRadiusMultiplier * FMath::Lerp(1.f, PathVanishExpandMultiplier, SubAlpha);
					const float Intensity = PathEmissiveIntensity * FMath::Lerp(1.f, PathVanishFlashMultiplier, SubAlpha);
					ApplyBeamColor(Beam, PathFoundColor, Intensity);
					ApplyBeamTransform(Beam.Mesh, Beam.Start, Beam.End, BeamRadius * Beam.CurrentRadiusScale);
				}
				else
				{
					if (!Beam.bVanishBurstSpawned)
					{
						Beam.bVanishBurstSpawned = true;
						SpawnOneShotFX(PathVanishBurstFX, Beam.End, PathVanishBurstScale);
					}

					const float SubAlpha = FMath::InterpEaseIn(0.f, 1.f, (Alpha - ExpandPeakAlpha) / (1.f - ExpandPeakAlpha), 2.f);
					Beam.CurrentRadiusScale = PathBeamRadiusMultiplier * FMath::Lerp(PathVanishExpandMultiplier, 0.f, SubAlpha);
					const float Intensity = FMath::Lerp(PathEmissiveIntensity * PathVanishFlashMultiplier, 0.f, SubAlpha);
					ApplyBeamColor(Beam, PathFoundColor, Intensity);
					ApplyBeamTransform(Beam.Mesh, Beam.Start, Beam.End, BeamRadius * Beam.CurrentRadiusScale);

					if (Alpha >= 1.f)
					{
						Beam.Mesh->SetVisibility(false);
					}
				}
			}
			continue;
		}

		// 3) 최종 경로: 흰색 -> 연노랑 보간
		if (Beam.bHighlightTriggered && Beam.ColorBlendElapsed < ColorTransitionDuration)
		{
			Beam.ColorBlendElapsed = FMath::Min(Beam.ColorBlendElapsed + DeltaTime, ColorTransitionDuration);
			const float Alpha = FMath::SmoothStep(0.f, 1.f, Beam.ColorBlendElapsed / ColorTransitionDuration);

			const FLinearColor BlendedColor = FMath::Lerp(SearchingColor, PathFoundColor, Alpha);
			const float BlendedIntensity = FMath::Lerp(SearchingEmissiveIntensity, PathEmissiveIntensity, Alpha);
			ApplyBeamColor(Beam, BlendedColor, BlendedIntensity);

			Beam.CurrentRadiusScale = FMath::Lerp(1.f, PathBeamRadiusMultiplier, Alpha);
			if (Beam.GrowElapsed >= BeamGrowDuration)
			{
				ApplyBeamTransform(Beam.Mesh, Beam.Start, Beam.End, BeamRadius * Beam.CurrentRadiusScale);
			}
		}
		// 4) 최종 경로 외 곁가지 처리 (흰색 가지 정리 단계)
		else if ((NavState == ENavState::FadingSideBranches || NavState == ENavState::Completed) && !Beam.bOnFinalPath && SideBranchMode != EPrimSideBranchMode::KeepFull)
		{
			if (SideBranchFadeDuration <= KINDA_SMALL_NUMBER)
			{
				if (!Beam.bSideBranchFadeFinished)
				{
					Beam.bSideBranchFadeFinished = true;
					ApplySideBranchFade(Beam, 1.f);
				}
			}
			else if (!Beam.bSideBranchFadeFinished && Beam.ColorBlendElapsed < SideBranchFadeDuration)
			{
				Beam.ColorBlendElapsed = FMath::Min(Beam.ColorBlendElapsed + DeltaTime, SideBranchFadeDuration);
				const float Alpha = FMath::SmoothStep(0.f, 1.f, Beam.ColorBlendElapsed / SideBranchFadeDuration);
				ApplySideBranchFade(Beam, Alpha);
				if (Beam.ColorBlendElapsed >= SideBranchFadeDuration)
				{
					Beam.bSideBranchFadeFinished = true;
				}
			}
		}
	}
}

APrimNavigator::FBeamVisual& APrimNavigator::AcquireBeamVisual(int32 Index)
{
	while (BeamPool.Num() <= Index)
	{
		UStaticMeshComponent* NewMesh = NewObject<UStaticMeshComponent>(this);
		NewMesh->SetupAttachment(SceneRoot);
		NewMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		NewMesh->SetCastShadow(false);
		if (CachedCylinderMesh)
		{
			NewMesh->SetStaticMesh(CachedCylinderMesh);
		}
		if (BeamMaterial)
		{
			NewMesh->SetMaterial(0, BeamMaterial);
		}
		NewMesh->RegisterComponent();

		FBeamVisual& Entry = BeamPool.AddDefaulted_GetRef();
		Entry.Mesh = NewMesh;
		Entry.MID = NewMesh->CreateDynamicMaterialInstance(0);
	}

	FBeamVisual& Beam = BeamPool[Index];
	if (Beam.Mesh)
	{
		if (BeamMaterial && Beam.Mesh->GetMaterial(0) != BeamMaterial)
		{
			Beam.Mesh->SetMaterial(0, BeamMaterial);
			Beam.MID = Beam.Mesh->CreateDynamicMaterialInstance(0);
		}
		Beam.Mesh->SetVisibility(true);
	}
	return Beam;
}

void APrimNavigator::ApplyBeamTransform(UStaticMeshComponent* Mesh, const FVector& A, const FVector& B, float Radius) const
{
	if (!Mesh)
	{
		return;
	}

	const FVector Delta = B - A;
	const float Length = Delta.Size();
	if (Length <= KINDA_SMALL_NUMBER || Radius <= KINDA_SMALL_NUMBER)
	{
		Mesh->SetWorldLocation(A);
		Mesh->SetWorldScale3D(FVector(0.001f));
		return;
	}

	const FVector MidPoint = (A + B) * 0.5f;
	const FQuat Rotation = FRotationMatrix::MakeFromZ(Delta / Length).ToQuat();
	// Engine Cylinder 기본 크기: 지름 100cm (반지름 50cm), 높이 100cm
	const float XYScale = Radius / 50.f;
	const float ZScale = Length / 100.f;

	Mesh->SetWorldLocationAndRotation(MidPoint, Rotation);
	Mesh->SetWorldScale3D(FVector(XYScale, XYScale, ZScale));
}

void APrimNavigator::ApplyBeamColor(FBeamVisual& Beam, const FLinearColor& Color, float EmissiveMultiplier) const
{
	if (Beam.MID)
	{
		Beam.MID->SetVectorParameterValue(ColorParamName, Color * EmissiveMultiplier);
	}
}

void APrimNavigator::ApplySideBranchFade(FBeamVisual& Beam, float Alpha) const
{
	if (SideBranchMode == EPrimSideBranchMode::KeepDimmed)
	{
		const FLinearColor Blended = FMath::Lerp(SearchingColor, DimmedBranchColor, Alpha);
		const float Intensity = FMath::Lerp(SearchingEmissiveIntensity, SearchingEmissiveIntensity * 0.45f, Alpha);
		ApplyBeamColor(Beam, Blended, Intensity);
	}
	else if (SideBranchMode == EPrimSideBranchMode::FadeOut)
	{
		const float RadiusScale = FMath::Lerp(1.f, 0.f, Alpha);
		Beam.CurrentRadiusScale = RadiusScale;
		ApplyBeamTransform(Beam.Mesh, Beam.Start, Beam.End, BeamRadius * RadiusScale);
		ApplyBeamColor(Beam, SearchingColor, FMath::Lerp(SearchingEmissiveIntensity, 0.f, Alpha));
		if (Alpha >= 1.f && Beam.Mesh)
		{
			Beam.Mesh->SetVisibility(false);
		}
	}
}

void APrimNavigator::SpawnOneShotFX(UNiagaraSystem* System, const FVector& Location, float Scale) const
{
	if (System && GetWorld())
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			System,
			Location,
			FRotator::ZeroRotator,
			FVector(FMath::Max(Scale, 0.01f)));
	}
}
