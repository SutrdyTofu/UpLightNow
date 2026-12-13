// InteractNoteComponent.cpp

#include "InteractNoteComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

UInteractNoteComponent::UInteractNoteComponent()
{
	InteractDistance = 250.f;
}

UStaticMesh* UInteractNoteComponent::GetPreviewMesh() const
{
	if (PreviewMeshOverride)
	{
		return PreviewMeshOverride;
	}
	if (const AActor* Owner = GetOwner())
	{
		if (const UStaticMeshComponent* MeshComp = Owner->FindComponentByClass<UStaticMeshComponent>())
		{
			return MeshComp->GetStaticMesh();
		}
	}
	return nullptr;
}

FText UInteractNoteComponent::GetDisplayTitle() const
{
	if (!Title.IsEmpty())
	{
		return Title;
	}
	const AActor* Owner = GetOwner();
	return Owner ? FText::FromString(Owner->GetActorNameOrLabel()) : FText::GetEmpty();
}
