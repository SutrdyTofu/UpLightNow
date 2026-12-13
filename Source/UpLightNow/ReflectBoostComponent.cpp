// ReflectBoostComponent.cpp

#include "ReflectBoostComponent.h"

#include "TeleportCharacter.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

UReflectBoostComponent::UReflectBoostComponent()
{
	InteractDistance = 100.f;

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> BurstFX(TEXT("/Game/FX/NS_BookBurst.NS_BookBurst"));
	if (BurstFX.Succeeded())
	{
		UseFX = BurstFX.Object;
	}
}

FText UReflectBoostComponent::GetPromptText() const
{
	// "[F] 반사 강화"
	return FText::FromString(TEXT("[F]  \uBC18\uC0AC \uAC15\uD654"));
}

bool UReflectBoostComponent::Apply(APlayerController* PC)
{
	ATeleportCharacter* Character = PC ? Cast<ATeleportCharacter>(PC->GetPawn()) : nullptr;
	if (!Character)
	{
		return false;
	}

	Character->GrantReflectBoost();

	// 상호작용 순간 오브젝트 중심에서 빛 파티클이 팡 터짐
	if (UseFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, UseFX, GetCenter());
	}
	if (BoostSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, BoostSound, GetCenter());
	}

	if (bConsumeOnUse)
	{
		if (AActor* Owner = GetOwner())
		{
			Owner->SetActorHiddenInGame(true);
			Owner->SetActorEnableCollision(false);
		}
	}
	return true;
}
