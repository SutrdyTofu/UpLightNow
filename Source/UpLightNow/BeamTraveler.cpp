// BeamTraveler.cpp

#include "BeamTraveler.h"

#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

ABeamTraveler::ABeamTraveler()
{
	PrimaryActorTick.bCanEverTick = true;
	SetCanBeDamaged(false);

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	// 기본 모양: 엔진 구체를 지름 30cm로 줄여서 사용. 연출 전용이라 콜리전 없음
	Orb = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Orb"));
	Orb->SetupAttachment(SceneRoot);
	Orb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Orb->SetCastShadow(false);
	Orb->SetRelativeScale3D(FVector(0.3f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		Orb->SetStaticMesh(SphereMesh.Object);
		SphereMeshAsset = SphereMesh.Object;
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded())
	{
		CylinderMesh = CylMesh.Object;
	}
	BeamMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/FX/M_LightBeam.M_LightBeam")));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (ShapeMaterial.Succeeded())
	{
		OrbMaterial = ShapeMaterial.Object;
	}

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(SceneRoot);
	Glow->SetLightColor(OrbColor);
	Glow->SetIntensity(8000.f);
	Glow->SetAttenuationRadius(450.f);
	Glow->SetCastShadows(false);

	Trail = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Trail"));
	Trail->SetupAttachment(SceneRoot);
	Trail->bAutoActivate = false;

	// 캐릭터 카메라와 같은 오버더숄더 배치. 회전은 월드 기준으로 직접 지정 (컨트롤러 회전을 따라감)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(SceneRoot);
	CameraBoom->SetUsingAbsoluteRotation(true);
	CameraBoom->TargetArmLength = 300.f;
	CameraBoom->SocketOffset = FVector(0.f, 60.f, 60.f);
	CameraBoom->bDoCollisionTest = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 12.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
}

void ABeamTraveler::BeginPlay()
{
	Super::BeginPlay();

	if (OrbMaterial)
	{
		Orb->SetMaterial(0, OrbMaterial);
	}
	if (UMaterialInstanceDynamic* MID = Orb->CreateDynamicMaterialInstance(0))
	{
		MID->SetVectorParameterValue(OrbColorParamName, OrbColor);
	}
	Glow->SetLightColor(OrbColor);

	OrbBaseScale = Orb->GetRelativeScale3D();
	GlowBaseIntensity = Glow->Intensity;

	// 구체를 투명하게: 메시만 숨기고 빛(Glow)과 꼬리 파티클은 그대로 둠
	Orb->SetVisibility(bShowOrb);

	// 빛 기둥 머티리얼 준비
	if (bShowBeam)
	{
		UMaterialInterface* Mat = BeamMaterial.LoadSynchronous();
		if (!Mat)
		{
			Mat = OrbMaterial;
		}
		if (Mat)
		{
			BeamMID = UMaterialInstanceDynamic::Create(Mat, this);
			BeamMID->SetVectorParameterValue(TEXT("Color"), BeamColor);
			BeamMID->SetScalarParameterValue(TEXT("Intensity"), BeamIntensity);
		}
	}
}

UStaticMeshComponent* ABeamTraveler::AddBeamPiece(UStaticMesh* Mesh)
{
	if (!Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
	Piece->SetStaticMesh(Mesh);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetCastShadow(false);
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetUsingAbsoluteLocation(true);
	Piece->SetUsingAbsoluteRotation(true);
	Piece->SetUsingAbsoluteScale(true);
	if (BeamMID)
	{
		Piece->SetMaterial(0, BeamMID);
	}
	Piece->SetupAttachment(SceneRoot);
	Piece->RegisterComponent();
	return Piece;
}

void ABeamTraveler::PlaceSegment(UStaticMeshComponent* Piece, const FVector& A, const FVector& B) const
{
	if (!Piece)
	{
		return;
	}
	const FVector Dir = B - A;
	const float Len = Dir.Size();
	if (Len < 0.5f)
	{
		Piece->SetVisibility(false);
		return;
	}
	// 엔진 원기둥: 높이 100, 지름 100, Z축 방향, 중심이 원점
	const float Thick = BeamDiameter / 100.f * BeamAlpha;
	Piece->SetWorldLocationAndRotation((A + B) * 0.5f, FRotationMatrix::MakeFromZ(Dir / Len).Rotator());
	Piece->SetWorldScale3D(FVector(Thick, Thick, Len / 100.f));
	Piece->SetVisibility(true);
}

void ABeamTraveler::BeginBeamSegment(const FVector& Start, bool bAddJoint)
{
	if (!bShowBeam)
	{
		return;
	}
	if (bAddJoint)
	{
		if (UStaticMeshComponent* Joint = AddBeamPiece(SphereMeshAsset))
		{
			const float Thick = BeamDiameter / 100.f * BeamAlpha;
			Joint->SetWorldLocation(Start);
			Joint->SetWorldScale3D(FVector(Thick));
			BeamJoints.Add(Joint);
		}
	}
	CurrentSegmentStart = Start;
	CurrentSegment = AddBeamPiece(CylinderMesh);
	if (CurrentSegment)
	{
		CurrentSegment->SetVisibility(false);
		BeamSegments.Add(CurrentSegment);
	}
}

void ABeamTraveler::EndBeamSegment(const FVector& End)
{
	if (CurrentSegment)
	{
		PlaceSegment(CurrentSegment, CurrentSegmentStart, End);
	}
	CurrentSegment = nullptr;
}

void ABeamTraveler::ApplyBeamThickness()
{
	const float Thick = BeamDiameter / 100.f * BeamAlpha;
	for (UStaticMeshComponent* Seg : BeamSegments)
	{
		if (Seg)
		{
			const FVector S = Seg->GetComponentScale();
			Seg->SetWorldScale3D(FVector(Thick, Thick, S.Z));
		}
	}
	for (UStaticMeshComponent* Joint : BeamJoints)
	{
		if (Joint)
		{
			Joint->SetWorldScale3D(FVector(Thick));
		}
	}
}

void ABeamTraveler::HideBeam()
{
	for (UStaticMeshComponent* Seg : BeamSegments)
	{
		if (Seg)
		{
			Seg->SetVisibility(false);
		}
	}
	for (UStaticMeshComponent* Joint : BeamJoints)
	{
		if (Joint)
		{
			Joint->SetVisibility(false);
		}
	}
}

void ABeamTraveler::SetOrbAlpha(float Alpha)
{
	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
	Orb->SetRelativeScale3D(OrbBaseScale * FMath::Max(Alpha, 0.001f));
	Glow->SetIntensity(GlowBaseIntensity * Alpha);
}

void ABeamTraveler::StartTravel(const TArray<TArray<FVector>>& InSections, float InSpeed)
{
	Sections = InSections;
	Speed = InSpeed > KINDA_SMALL_NUMBER ? InSpeed : 3000.f;
	SectionIndex = 0;
	PointIndex = 0;

	if (Sections.Num() == 0 || Sections[0].Num() == 0)
	{
		bTraveling = true; // Finish 안에서 알림이 가도록
		Finish();
		return;
	}

	SetActorLocation(Sections[0][0]);
	BeginBeamSegment(Sections[0][0], true);
	if (AController* Controller = FollowController.Get())
	{
		CameraBoom->SetWorldRotation(Controller->GetControlRotation());
	}

	if (TrailSystem)
	{
		Trail->SetAsset(TrailSystem);
		Trail->Activate(true);
	}

	// 구체가 0에서 커지면서 나타남
	if (GrowTime > KINDA_SMALL_NUMBER)
	{
		GrowElapsed = 0.f;
		bGrowing = true;
		SetOrbAlpha(0.f);
	}

	bTraveling = true;
	if (TravelLoopSound)
	{
		TravelAudio = UGameplayStatics::SpawnSoundAttached(TravelLoopSound, GetRootComponent());
	}
	OnTravelStarted();
}

void ABeamTraveler::StopTravelSound()
{
	if (TravelAudio)
	{
		TravelAudio->FadeOut(0.2f, 0.f);
		TravelAudio = nullptr;
	}
}

void ABeamTraveler::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// 카메라는 플레이어가 마우스로 돌리는 방향을 따라감
	if (AController* Controller = FollowController.Get())
	{
		CameraBoom->SetWorldRotation(Controller->GetControlRotation());
	}

	if (bGrowing)
	{
		GrowElapsed += DeltaTime;
		SetOrbAlpha(GrowElapsed / GrowTime);
		bGrowing = GrowElapsed < GrowTime;
	}

	if (bDisappearing)
	{
		DisappearElapsed += DeltaTime;
		SetOrbAlpha(1.f - DisappearElapsed / DisappearDuration);
		BeamAlpha = FMath::Clamp(1.f - DisappearElapsed / DisappearDuration, 0.f, 1.f);
		ApplyBeamThickness();
		if (DisappearElapsed >= DisappearDuration)
		{
			bDisappearing = false;
			Vanish();
		}
	}

	if (!bTraveling)
	{
		return;
	}

	// 이번 프레임에 이동할 거리만큼 경로 점들을 차례로 소모
	float Remaining = Speed * DeltaTime;
	while (bTraveling && Remaining > KINDA_SMALL_NUMBER)
	{
		const TArray<FVector>& Points = Sections[SectionIndex];

		// 현재 구간 끝
		if (PointIndex + 1 >= Points.Num())
		{
			// 다음 구간(포탈 출구)이 있으면 그 시작점으로 바로 넘어감
			if (SectionIndex + 1 < Sections.Num() && Sections[SectionIndex + 1].Num() > 0)
			{
				const FVector Entry = GetActorLocation();
				++SectionIndex;
				PointIndex = 0;
				const FVector Exit = Sections[SectionIndex][0];

				// 빛 기둥도 입구에서 끊고 출구에서 새로 시작
				EndBeamSegment(Entry);

				// 꼬리가 입구-출구 사이를 잇지 않도록 끊었다가 다시 시작
				const bool bTrailActive = Trail->IsActive();
				if (bTrailActive)
				{
					Trail->DeactivateImmediate();
				}
				SetActorLocation(Exit);
				BeginBeamSegment(Exit, true);
				if (bTrailActive)
				{
					Trail->Activate(true);
				}

				SpawnOneShot(PortalJumpSystem, Entry);
				SpawnOneShot(PortalJumpSystem, Exit);
				OnPortalJump(Entry, Exit);
				if (PortalSound)
				{
					UGameplayStatics::PlaySoundAtLocation(this, PortalSound, Exit);
				}
				continue;
			}

			Finish();
			break;
		}

		const FVector Current = GetActorLocation();
		const FVector Target = Points[PointIndex + 1];
		const float Dist = FVector::Dist(Current, Target);

		if (Dist <= Remaining)
		{
			SetActorLocation(Target);
			Remaining -= Dist;
			++PointIndex;

			// 꺾이는 점(= 거울 반사 지점): 지금 직선을 여기서 마무리하고, 구체로 이은 뒤 새 직선 시작
			if (PointIndex + 1 < Points.Num())
			{
				EndBeamSegment(Target);
				BeginBeamSegment(Target, true);
				if (ReflectSound)
				{
					UGameplayStatics::PlaySoundAtLocation(this, ReflectSound, Target);
				}
			}
		}
		else
		{
			SetActorLocation(Current + (Target - Current) / Dist * Remaining);
			Remaining = 0.f;
		}
	}

	// 지금 직선은 빛 위치까지 늘어남
	if (CurrentSegment)
	{
		PlaceSegment(CurrentSegment, CurrentSegmentStart, GetActorLocation());
	}
}

void ABeamTraveler::Finish()
{
	if (!bTraveling)
	{
		return;
	}
	bTraveling = false;
	EndBeamSegment(GetActorLocation());
	StopTravelSound();

	// 도착만 알림. 사라지는 연출은 캐릭터가 Disappear로 타이밍을 정함
	OnTravelFinished(GetActorLocation());
	OnFinished.ExecuteIfBound();
	OnFinished.Unbind();
}

void ABeamTraveler::Disappear(float Duration)
{
	if (bVanished || bDisappearing)
	{
		return;
	}
	bGrowing = false;

	if (Duration <= KINDA_SMALL_NUMBER)
	{
		Vanish();
		return;
	}
	DisappearDuration = Duration;
	DisappearElapsed = 0.f;
	bDisappearing = true;
}

void ABeamTraveler::Vanish()
{
	if (bVanished)
	{
		return;
	}
	bVanished = true;

	// 구체와 빛은 바로 끄고, 꼬리 파티클은 자연스럽게 사라지도록 방출만 멈춤
	Orb->SetVisibility(false);
	Glow->SetVisibility(false);
	HideBeam();
	Trail->Deactivate();
	SpawnOneShot(FinishSystem, GetActorLocation());

	SetLifeSpan(FMath::Max(LingerTime, 0.05f));
}

void ABeamTraveler::Destroyed()
{
	StopTravelSound();
	// 도착 전에 지워진 경우에도 캐릭터가 숨은 채로 남지 않도록 알림
	if (bTraveling)
	{
		bTraveling = false;
		OnFinished.ExecuteIfBound();
		OnFinished.Unbind();
	}
	Super::Destroyed();
}

void ABeamTraveler::SpawnOneShot(UNiagaraSystem* System, const FVector& Location) const
{
	if (System)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, Location);
	}
}
