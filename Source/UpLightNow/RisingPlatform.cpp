// RisingPlatform.cpp

#include "RisingPlatform.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

ARisingPlatform::ARisingPlatform()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	Platform = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Platform"));
	Platform->SetupAttachment(SceneRoot);
	Platform->SetMobility(EComponentMobility::Movable);
	Platform->SetCollisionProfileName(TEXT("BlockAll"));
	Platform->SetRelativeScale3D(FVector(3.f, 3.f, 0.3f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		Platform->SetStaticMesh(CubeMesh.Object);
	}

	StepTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("StepTrigger"));
	StepTrigger->SetupAttachment(SceneRoot);
	StepTrigger->SetMobility(EComponentMobility::Movable);
	StepTrigger->SetCollisionProfileName(TEXT("OverlapOnlyPawn"));
	StepTrigger->SetGenerateOverlapEvents(true);
	StepTrigger->SetCanEverAffectNavigation(false);
}

void ARisingPlatform::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateTriggerShape();
}

void ARisingPlatform::UpdateTriggerShape()
{
	if (!Platform || !StepTrigger)
	{
		return;
	}
	PlatformBaseLocation = Platform->GetRelativeLocation();

	// 발판 메시의 윗면에 얇은 감지 박스를 올려 둠
	FVector Extent(50.f, 50.f, 50.f);
	FVector Center = FVector::ZeroVector;
	float TopZ = 50.f;
	if (const UStaticMesh* Mesh = Platform->GetStaticMesh())
	{
		const FBox LocalBox = Mesh->GetBoundingBox();
		const FVector Scale = Platform->GetRelativeScale3D().GetAbs();
		Extent = LocalBox.GetExtent() * Scale;
		Center = LocalBox.GetCenter() * Scale;
		TopZ = LocalBox.Max.Z * Scale.Z;
	}
	constexpr float TriggerHalfHeight = 30.f;
	TriggerOffset = FVector(Center.X, Center.Y, TopZ + TriggerHalfHeight);
	StepTrigger->SetBoxExtent(FVector(FMath::Max(Extent.X - 5.f, 10.f), FMath::Max(Extent.Y - 5.f, 10.f), TriggerHalfHeight));
	StepTrigger->SetRelativeLocation(PlatformBaseLocation + TriggerOffset);
}

void ARisingPlatform::BeginPlay()
{
	Super::BeginPlay();
	UpdateTriggerShape();
	StepTrigger->OnComponentBeginOverlap.AddDynamic(this, &ARisingPlatform::OnTriggerBegin);
	StepTrigger->OnComponentEndOverlap.AddDynamic(this, &ARisingPlatform::OnTriggerEnd);

	// 시작할 때 이미 올라서 있는 경우
	TArray<AActor*> Overlapping;
	StepTrigger->GetOverlappingActors(Overlapping);
	for (AActor* Actor : Overlapping)
	{
		if (IsRider(Actor))
		{
			++RiderCount;
		}
	}
	if (RiderCount > 0)
	{
		State = EPlatformState::WaitingToRise;
		Timer = 0.f;
		SetActorTickEnabled(true);
	}
}

bool ARisingPlatform::IsRider(const AActor* Actor) const
{
	const APawn* Pawn = Cast<APawn>(Actor);
	if (!Pawn)
	{
		return false;
	}
	return !bPlayerOnly || Pawn->IsPlayerControlled();
}

void ARisingPlatform::OnTriggerBegin(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!IsRider(OtherActor))
	{
		return;
	}
	++RiderCount;

	if (State == EPlatformState::Bottom)
	{
		State = EPlatformState::WaitingToRise;
		Timer = 0.f;
	}
	else if (State == EPlatformState::Returning || State == EPlatformState::WaitingToReturn)
	{
		// 내려가던 중 다시 밟으면 다시 올라감
		State = EPlatformState::Rising;
		BeginMoveSound();
		OnStartRising();
	}
	SetActorTickEnabled(true);
}

void ARisingPlatform::OnTriggerEnd(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (IsRider(OtherActor))
	{
		RiderCount = FMath::Max(0, RiderCount - 1);
		SetActorTickEnabled(true);
	}
}

void ARisingPlatform::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	switch (State)
	{
	case EPlatformState::WaitingToRise:
		Timer += DeltaTime;
		if (RiderCount == 0)
		{
			// 올라가기 전에 내렸으면 취소
			State = EPlatformState::Bottom;
			SetActorTickEnabled(false);
		}
		else if (Timer >= StartDelay)
		{
			State = EPlatformState::Rising;
			BeginMoveSound();
			OnStartRising();
		}
		break;

	case EPlatformState::Rising:
		Alpha = FMath::Min(1.f, Alpha + DeltaTime / FMath::Max(RiseDuration, 0.05f));
		ApplyAlpha();
		if (Alpha >= 1.f)
		{
			State = EPlatformState::Top;
			EndMoveSound();
			OnReachedTop();
		}
		break;

	case EPlatformState::Top:
		if (bReturnWhenEmpty && RiderCount == 0)
		{
			State = EPlatformState::WaitingToReturn;
			Timer = 0.f;
		}
		else
		{
			SetActorTickEnabled(false);
		}
		break;

	case EPlatformState::WaitingToReturn:
		if (RiderCount > 0)
		{
			State = EPlatformState::Top;
			break;
		}
		Timer += DeltaTime;
		if (Timer >= ReturnDelay)
		{
			State = EPlatformState::Returning;
			BeginMoveSound();
			OnStartReturning();
		}
		break;

	case EPlatformState::Returning:
		Alpha = FMath::Max(0.f, Alpha - DeltaTime / FMath::Max(ReturnDuration, 0.05f));
		ApplyAlpha();
		if (Alpha <= 0.f)
		{
			State = EPlatformState::Bottom;
			EndMoveSound();
			OnReachedBottom();
			if (RiderCount > 0)
			{
				State = EPlatformState::WaitingToRise;
				Timer = 0.f;
			}
			else
			{
				SetActorTickEnabled(false);
			}
		}
		break;

	case EPlatformState::Bottom:
	default:
		SetActorTickEnabled(false);
		break;
	}
}

void ARisingPlatform::ApplyAlpha()
{
	// 출발/도착이 부드럽도록 SmoothStep
	const float Eased = FMath::SmoothStep(0.f, 1.f, Alpha);
	const FVector Offset(0.f, 0.f, RiseHeight * Eased);
	Platform->SetRelativeLocation(PlatformBaseLocation + Offset);
	StepTrigger->SetRelativeLocation(PlatformBaseLocation + TriggerOffset + Offset);
}

void ARisingPlatform::BeginMoveSound()
{
	if (MoveStartSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, MoveStartSound, Platform->GetComponentLocation());
	}
	if (MoveLoopSound && !MoveAudio)
	{
		MoveAudio = UGameplayStatics::SpawnSoundAttached(MoveLoopSound, Platform);
	}
}

void ARisingPlatform::EndMoveSound()
{
	if (MoveAudio)
	{
		MoveAudio->FadeOut(0.15f, 0.f);
		MoveAudio = nullptr;
	}
	if (MoveStopSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, MoveStopSound, Platform->GetComponentLocation());
	}
}
