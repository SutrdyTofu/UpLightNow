// LightBlockSequencer.cpp

#include "LightBlockSequencer.h"

#include "RunEndingSubsystem.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ALightBlockSequencer::ALightBlockSequencer()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> FormFX(TEXT("/Game/FX/NS_LightBlockForm.NS_LightBlockForm"));
	if (FormFX.Succeeded())
	{
		AppearFX = FormFX.Object;
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlowMat(TEXT("/Game/FX/M_LightToBlock.M_LightToBlock"));
	if (GlowMat.Succeeded())
	{
		GlowOverlayMaterial = GlowMat.Object;
	}
}

void ALightBlockSequencer::BeginPlay()
{
	Super::BeginPlay();

	if (bHideBlocksAtStart)
	{
		for (AActor* Block : Blocks)
		{
			if (Block)
			{
				Block->SetActorHiddenInGame(true);
				Block->SetActorEnableCollision(false);
			}
		}
	}
}

bool ALightBlockSequencer::IsPlayerOnTrigger() const
{
	return IsPlayerOn(TriggerActor);
}

bool ALightBlockSequencer::IsPlayerOn(const AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const ACharacter* Character = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	const UPrimitiveComponent* Base = Character ? Character->GetMovementBase() : nullptr;
	return Base && Base->GetOwner() == Actor;
}

void ALightBlockSequencer::StartSequence()
{
	if (bStarted)
	{
		return;
	}
	bStarted = true;
	bFinished = false;
	NextIndex = 0;
	Timer = StartDelay;
	CurrentInterval = FirstInterval;
	PendingReveals.Reset();
}

void ALightBlockSequencer::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bStarted && IsPlayerOnTrigger())
	{
		StartSequence();
	}

	if (bStarted && !bFinished)
	{
		Timer -= DeltaTime;
		// 일정(Timer)은 파티클 기준. 블럭은 ParticleLeadTime 뒤에 나타남
		while (Timer <= 0.f && NextIndex < Blocks.Num())
		{
			SpawnAppearFX(NextIndex);
			PendingReveals.Add(TPair<int32, float>(NextIndex, ParticleLeadTime + Timer));
			++NextIndex;
			Timer += CurrentInterval;
			CurrentInterval = FMath::Max(MinInterval, CurrentInterval * IntervalMultiplier);
		}
		for (int32 i = 0; i < PendingReveals.Num();)
		{
			PendingReveals[i].Value -= DeltaTime;
			if (PendingReveals[i].Value <= 0.f)
			{
				RevealBlock(PendingReveals[i].Key);
				PendingReveals.RemoveAt(i);
			}
			else
			{
				++i;
			}
		}
		if (NextIndex >= Blocks.Num() && PendingReveals.Num() == 0)
		{
			bFinished = true;
			OnSequenceFinished();
		}
	}

	// 마지막 블럭을 밟으면 플레이 기록 확정
	if (bFinished && bStopRunTimerOnLastBlock && !bTimerStopped && Blocks.Num() > 0 && IsPlayerOn(Blocks.Last().Get()))
	{
		bTimerStopped = true;
		if (URunEndingSubsystem* Sub = GetWorld() ? GetWorld()->GetSubsystem<URunEndingSubsystem>() : nullptr)
		{
			Sub->StopTimer();
		}
	}

	UpdateGlows(DeltaTime);
}

void ALightBlockSequencer::SpawnAppearFX(int32 Index)
{
	AActor* Block = Blocks.IsValidIndex(Index) ? Blocks[Index].Get() : nullptr;
	if (!Block || !AppearFX)
	{
		return;
	}
	FVector Origin, Extent;
	Block->GetActorBounds(false, Origin, Extent);
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, AppearFX, Origin, Block->GetActorRotation());
}

void ALightBlockSequencer::RevealBlock(int32 Index)
{
	AActor* Block = Blocks.IsValidIndex(Index) ? Blocks[Index].Get() : nullptr;
	if (!Block)
	{
		return;
	}

	Block->SetActorHiddenInGame(false);
	Block->SetActorEnableCollision(true);

	FVector Origin, Extent;
	Block->GetActorBounds(true, Origin, Extent);

	// 1) 파티클은 SpawnAppearFX에서 ParticleLeadTime 만큼 먼저 나옴
	if (AppearSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, AppearSound, Origin);
	}

	// 2) 메시가 흰 빛으로 빛나다가 돌로 굳음 (오버레이 머티리얼) + 살짝 커지며 나타남
	if (GlowOverlayMaterial)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(GlowOverlayMaterial, this);
		MID->SetScalarParameterValue(TEXT("Fade"), 1.f);
		MID->SetScalarParameterValue(TEXT("Intensity"), GlowIntensity);
		TArray<UMeshComponent*> Meshes;
		Block->GetComponents<UMeshComponent>(Meshes);
		for (UMeshComponent* Mesh : Meshes)
		{
			Mesh->SetOverlayMaterial(MID);
		}
		GlowMIDs.Add(MID);
		GlowBlocks.Add(Block);
		GlowElapsed.Add(0.f);
		GlowBaseScale.Add(Block->GetActorScale3D());
		Block->SetActorScale3D(Block->GetActorScale3D() * StartScale);
	}

	OnBlockAppeared(Block, Index);
}

void ALightBlockSequencer::UpdateGlows(float DeltaTime)
{
	for (int32 i = GlowBlocks.Num() - 1; i >= 0; --i)
	{
		AActor* Block = GlowBlocks[i].Get();
		UMaterialInstanceDynamic* MID = GlowMIDs[i];
		if (!Block || !MID)
		{
			GlowBlocks.RemoveAt(i);
			GlowMIDs.RemoveAt(i);
			GlowElapsed.RemoveAt(i);
			GlowBaseScale.RemoveAt(i);
			continue;
		}

		GlowElapsed[i] += DeltaTime;
		const float Alpha = FMath::Clamp(GlowElapsed[i] / FMath::Max(GlowDuration, 0.05f), 0.f, 1.f);
		const float Eased = FMath::SmoothStep(0.f, 1.f, Alpha);
		MID->SetScalarParameterValue(TEXT("Fade"), FMath::Lerp(1.f, FinalGlow, Eased));

		// 크기: 처음 30% 동안 StartScale -> 1 로 (빠르게 자리 잡음)
		const float ScaleAlpha = FMath::Clamp(Alpha / 0.3f, 0.f, 1.f);
		const float ScaleEase = 1.f - FMath::Square(1.f - ScaleAlpha);
		Block->SetActorScale3D(GlowBaseScale[i] * FMath::Lerp(StartScale, 1.f, ScaleEase));

		if (Alpha >= 1.f)
		{
			Block->SetActorScale3D(GlowBaseScale[i]);
			if (FinalGlow <= KINDA_SMALL_NUMBER)
			{
				TArray<UMeshComponent*> Meshes;
				Block->GetComponents<UMeshComponent>(Meshes);
				for (UMeshComponent* Mesh : Meshes)
				{
					Mesh->SetOverlayMaterial(nullptr);
				}
			}
			GlowBlocks.RemoveAt(i);
			GlowMIDs.RemoveAt(i);
			GlowElapsed.RemoveAt(i);
			GlowBaseScale.RemoveAt(i);
		}
	}
}
