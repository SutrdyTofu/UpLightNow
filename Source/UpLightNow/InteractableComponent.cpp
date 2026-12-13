// InteractableComponent.cpp

#include "InteractableComponent.h"

#include "InteractNoteSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UInteractableComponent::UInteractableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FText UInteractableComponent::GetPromptText() const
{
	return FText::FromString(/* "[F] 살펴보기" */ TEXT("[F]  \uC0B4\uD3B4\uBCF4\uAE30"));
}

void UInteractableComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UWorld* World = GetWorld())
	{
		if (UInteractNoteSubsystem* Subsystem = World->GetSubsystem<UInteractNoteSubsystem>())
		{
			Subsystem->RegisterInteractable(this);
		}
	}
}

void UInteractableComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UInteractNoteSubsystem* Subsystem = World->GetSubsystem<UInteractNoteSubsystem>())
		{
			Subsystem->UnregisterInteractable(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

float UInteractableComponent::GetDistanceTo(const FVector& Point) const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return TNumericLimits<float>::Max();
	}
	const FBox Box = Owner->GetComponentsBoundingBox(true);
	if (!Box.IsValid)
	{
		return FVector::Dist(Owner->GetActorLocation(), Point);
	}
	return FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(Point));
}

FVector UInteractableComponent::GetCenter() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return FVector::ZeroVector;
	}
	const FBox Box = Owner->GetComponentsBoundingBox(true);
	return Box.IsValid ? Box.GetCenter() : Owner->GetActorLocation();
}
