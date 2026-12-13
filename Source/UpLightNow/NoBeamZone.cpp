// NoBeamZone.cpp

#include "NoBeamZone.h"

#include "RunEndingSubsystem.h"

#include "Components/BoxComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace NoBeamZoneConst
{
	// ATeleportCharacter::BeamTraceChannel 기본값과 같은 채널 (프로젝트 설정의 Beam 트레이스 채널)
	static constexpr ECollisionChannel BeamChannel = ECC_GameTraceChannel1;
}

ANoBeamZone::ANoBeamZone()
{
	PrimaryActorTick.bCanEverTick = true;

	ZoneMessage = FText::FromString(TEXT("\uC2E0\uC131\uD55C \uC2E0\uC758 \uAD6C\uC5ED\uC5D0\uC11C \uC608\uC758\uB97C \uAC16\uCDB0\uB77C."));
	ZoneSubMessage = FText::FromString(TEXT("(\uBE5B\uC744 \uC3E0 \uC218 \uC5C6\uB2E4...)"));

	Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
	SetRootComponent(Zone);
	Zone->SetBoxExtent(FVector(300.f, 300.f, 200.f));
	Zone->SetGenerateOverlapEvents(true);
	Zone->SetCanEverAffectNavigation(false);
	Zone->ShapeColor = FColor(255, 80, 40);
	Zone->SetHiddenInGame(true);
	ApplyCollision();

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Fizzle(TEXT("/Game/FX/NS_NoBeamFizzle.NS_NoBeamFizzle"));
	if (Fizzle.Succeeded())
	{
		FizzleFX = Fizzle.Object;
	}
}

void ANoBeamZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyCollision();
}

void ANoBeamZone::ApplyCollision()
{
	if (!Zone)
	{
		return;
	}
	// 기본: 모두 무시 + 폰만 겹침(구역 안에 있는지 감지). 빛 채널은 옵션에 따라 막음
	Zone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Zone->SetCollisionObjectType(ECC_WorldStatic);
	Zone->SetCollisionResponseToAllChannels(ECR_Ignore);
	Zone->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Zone->SetCollisionResponseToChannel(NoBeamZoneConst::BeamChannel, bBlockOutsideBeams ? ECR_Block : ECR_Ignore);
}

ANoBeamZone* ANoBeamZone::FindZoneContaining(const AActor* Actor)
{
	if (!Actor)
	{
		return nullptr;
	}
	TArray<AActor*> Zones;
	Actor->GetOverlappingActors(Zones, ANoBeamZone::StaticClass());
	return Zones.Num() > 0 ? Cast<ANoBeamZone>(Zones[0]) : nullptr;
}

void ANoBeamZone::PlayFizzle(const FVector& Location) const
{
	if (FizzleFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, FizzleFX, Location);
	}
	if (FizzleSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FizzleSound, Location);
	}
}

void ANoBeamZone::BeginPlay()
{
	Super::BeginPlay();
	MessageAlpha = 0.f;
}

void ANoBeamZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveMessageWidget();
	Super::EndPlay(EndPlayReason);
}

bool ANoBeamZone::IsPlayerInside() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	return Pawn && Zone && Zone->IsOverlappingActor(Pawn);
}

void ANoBeamZone::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const bool bWantShow = bShowZoneMessage && IsPlayerInside() && !URunEndingSubsystem::IsEndingActiveIn(GetWorld());
	const float Step = DeltaTime / FMath::Max(MessageFadeTime, 0.01f);
	MessageAlpha = FMath::Clamp(MessageAlpha + (bWantShow ? Step : -Step), 0.f, 1.f);

	if (MessageAlpha > 0.f && !MessageWidget.IsValid())
	{
		CreateMessageWidget();
	}
	else if (MessageAlpha <= 0.f && MessageWidget.IsValid())
	{
		RemoveMessageWidget();
	}
}

void ANoBeamZone::CreateMessageWidget()
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}

	TWeakObjectPtr<ANoBeamZone> WeakThis(this);
	auto MakeColor = [WeakThis](float Mul) -> FSlateColor
	{
		const ANoBeamZone* Self = WeakThis.Get();
		if (!Self)
		{
			return FSlateColor(FLinearColor::Transparent);
		}
		FLinearColor C = Self->MessageColor;
		C.A *= Self->MessageAlpha * Mul;
		return FSlateColor(C);
	};
	auto MakeShadow = [WeakThis]() -> FLinearColor
	{
		const ANoBeamZone* Self = WeakThis.Get();
		return FLinearColor(0.f, 0.f, 0.f, Self ? 0.85f * Self->MessageAlpha : 0.f);
	};

	MessageWidget =
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, MessageTopOffset, 0.f, 0.f))
		.Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(ZoneMessage)
				.Justification(ETextJustify::Center)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", MessageFontSize))
				.ColorAndOpacity_Lambda([MakeColor]() { return MakeColor(1.f); })
				.ShadowOffset(FVector2D(2.f, 2.f))
				.ShadowColorAndOpacity_Lambda(MakeShadow)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(FMargin(0.f, 8.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(ZoneSubMessage)
				.Visibility(ZoneSubMessage.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
				.Justification(ETextJustify::Center)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", SubMessageFontSize))
				.ColorAndOpacity_Lambda([MakeColor]() { return MakeColor(0.8f); })
				.ShadowOffset(FVector2D(2.f, 2.f))
				.ShadowColorAndOpacity_Lambda(MakeShadow)
			]
		];

	Viewport->AddViewportWidgetContent(MessageWidget.ToSharedRef(), 30);
}

void ANoBeamZone::RemoveMessageWidget()
{
	if (!MessageWidget.IsValid())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(MessageWidget.ToSharedRef());
	}
	MessageWidget.Reset();
}

