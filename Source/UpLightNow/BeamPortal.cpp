// BeamPortal.cpp

#include "BeamPortal.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ABeamPortal::ABeamPortal()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	// 두께 5cm, 가로·세로 200cm 판. 로컬 X축이 포탈 면의 법선
	BeamCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("BeamCollision"));
	BeamCollision->SetupAttachment(SceneRoot);
	BeamCollision->SetBoxExtent(FVector(2.5f, 100.f, 100.f));

	// 기본 모양: 엔진 큐브를 판 모양으로 눌러서 사용 (콜리전 크기와 동일)
	PortalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PortalMesh"));
	PortalMesh->SetupAttachment(SceneRoot);
	PortalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		PortalMesh->SetStaticMesh(CubeMesh.Object);
		PortalMesh->SetRelativeScale3D(FVector(0.05f, 2.f, 2.f));
	}

#if WITH_EDITORONLY_DATA
	FacingArrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("FacingArrow"));
	if (FacingArrow)
	{
		FacingArrow->SetupAttachment(SceneRoot);
		FacingArrow->ArrowSize = 1.5f;
	}
#endif

	ApplyBeamCollision();
}

void ABeamPortal::ApplyBeamCollision()
{
	// 빛줄기만 막고, 캐릭터(Pawn)를 포함한 나머지는 전부 통과 → 캐릭터가 닿아도 아무 일 없음
	BeamCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BeamCollision->SetCollisionObjectType(ECC_WorldStatic);
	BeamCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	BeamCollision->SetCollisionResponseToChannel(BeamTraceChannel, ECR_Block);
	BeamCollision->SetGenerateOverlapEvents(false);
}

void ABeamPortal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 디테일 패널에서 BeamTraceChannel을 바꿨을 때도 반영
	ApplyBeamCollision();
}

void ABeamPortal::Destroyed()
{
	// 삭제되면 짝 포탈 쪽 연결도 해제 (한쪽만 남은 연결 방지)
	if (LinkedPortal && LinkedPortal->LinkedPortal == this)
	{
		LinkedPortal->Modify();
		LinkedPortal->LinkedPortal = nullptr;
	}

	Super::Destroyed();
}

// ============================ 연결 ============================

void ABeamPortal::SetLinkedPortal(ABeamPortal* NewLinked)
{
	// 자기 자신과는 연결 불가
	if (NewLinked == this)
	{
		NewLinked = nullptr;
	}

	// 1) 기존 짝과의 연결 해제
	if (LinkedPortal && LinkedPortal != NewLinked && LinkedPortal->LinkedPortal == this)
	{
		LinkedPortal->Modify();
		LinkedPortal->LinkedPortal = nullptr;
	}

	// 2) 새 짝이 다른 포탈과 연결되어 있었다면 그 연결 해제 (포탈은 1:1 짝만 허용)
	if (NewLinked && NewLinked->LinkedPortal && NewLinked->LinkedPortal != this)
	{
		ABeamPortal* NewLinkedOldPartner = NewLinked->LinkedPortal;
		if (NewLinkedOldPartner->LinkedPortal == NewLinked)
		{
			NewLinkedOldPartner->Modify();
			NewLinkedOldPartner->LinkedPortal = nullptr;
		}
	}

	// 3) 양방향 연결
	Modify();
	LinkedPortal = NewLinked;

	if (NewLinked)
	{
		NewLinked->Modify();
		NewLinked->LinkedPortal = this;
	}
}

#if WITH_EDITOR
void ABeamPortal::PreEditChange(FProperty* PropertyAboutToChange)
{
	Super::PreEditChange(PropertyAboutToChange);

	if (PropertyAboutToChange && PropertyAboutToChange->GetFName() == GET_MEMBER_NAME_CHECKED(ABeamPortal, LinkedPortal))
	{
		PreviousLinkedPortal = LinkedPortal;
	}
}

void ABeamPortal::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(ABeamPortal, LinkedPortal))
	{
		// 디테일 패널에서 값이 이미 바뀐 상태이므로, 이전 값으로 되돌린 뒤 SetLinkedPortal로 양쪽을 정리
		ABeamPortal* NewLinked = LinkedPortal;
		LinkedPortal = PreviousLinkedPortal.Get();
		PreviousLinkedPortal.Reset();
		SetLinkedPortal(NewLinked);
	}
}

void ABeamPortal::PostEditImport()
{
	Super::PostEditImport();

	// 복사/붙여넣기로 만든 포탈은 원본의 짝을 그대로 들고 오지만 상대는 원본을 가리킴 → 연결 해제
	if (LinkedPortal && LinkedPortal->LinkedPortal != this)
	{
		LinkedPortal = nullptr;
	}
}
#endif

// ============================ 빛줄기 변환 ============================

FVector ABeamPortal::TransformPointToLinked(const FVector& WorldPoint) const
{
	if (!LinkedPortal)
	{
		return WorldPoint;
	}

	FVector Local = GetActorTransform().InverseTransformPosition(WorldPoint);

	// 포탈 면 위로 투영 (출구에서는 면 위에서 시작)
	Local.X = 0.f;

	// 포탈 방향 기준 모드: 마주 보고 들어가서 등지고 나오므로 좌우가 뒤집힘
	if (bRotateWithPortal)
	{
		Local.Y = -Local.Y;
	}

	return LinkedPortal->GetActorTransform().TransformPosition(Local);
}

FVector ABeamPortal::TransformDirectionToLinked(const FVector& WorldDir) const
{
	// 월드 기준 모드(기본): 가던 방향 그대로
	if (!LinkedPortal || !bRotateWithPortal)
	{
		return WorldDir;
	}

	// 포탈 방향 기준 모드: 입구 기준 로컬 방향을 Z축 기준 180도 돌려서 출구 기준으로 변환
	FVector Local = GetActorTransform().InverseTransformVectorNoScale(WorldDir);
	Local = FVector(-Local.X, -Local.Y, Local.Z);

	return LinkedPortal->GetActorTransform().TransformVectorNoScale(Local).GetSafeNormal();
}
