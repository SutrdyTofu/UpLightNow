// AnkleChainComponent.cpp

#include "AnkleChainComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

UAnkleChainComponent::UAnkleChainComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// 애니메이션 및 Control Rig(Foot IK) 평가가 끝난 뒤 소켓 위치를 읽어 1프레임 밀림 방지
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	bTickInEditor = true;

	// 사슬은 순수 시각 연출: 이동/빔 스윕 콜리전에 절대 걸리지 않도록 차단
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetGenerateOverlapEvents(false);
	bCastDynamicShadow = true;
	CastShadow = true;
}

void UAnkleChainComponent::OnRegister()
{
	Super::OnRegister();

	if (USkeletalMeshComponent* MeshComp = ResolveTargetMesh())
	{
		AddTickPrerequisiteComponent(MeshComp);
	}
}

void UAnkleChainComponent::BeginPlay()
{
	Super::BeginPlay();

	bParticlesInitialized = false;
	if (USkeletalMeshComponent* MeshComp = ResolveTargetMesh())
	{
		AddTickPrerequisiteComponent(MeshComp);
	}
}

void UAnkleChainComponent::ResetChainPhysics()
{
	bParticlesInitialized = false;
}

USkeletalMeshComponent* UAnkleChainComponent::ResolveTargetMesh() const
{
	if (TargetMeshOverride)
	{
		return TargetMeshOverride;
	}

	if (USkeletalMeshComponent* ParentSkel = Cast<USkeletalMeshComponent>(GetAttachParent()))
	{
		return ParentSkel;
	}

	if (const ACharacter* OwnerChar = Cast<ACharacter>(GetOwner()))
	{
		return OwnerChar->GetMesh();
	}

	if (const AActor* OwnerActor = GetOwner())
	{
		return OwnerActor->FindComponentByClass<USkeletalMeshComponent>();
	}

	return nullptr;
}

bool UAnkleChainComponent::GetEndpointsWorld(USkeletalMeshComponent* MeshComp, FVector& OutStart, FVector& OutEnd, float& OutMeshScale) const
{
	if (!MeshComp || !MeshComp->GetSkeletalMeshAsset())
	{
		return false;
	}

	static const FName FallbackLeftBone(TEXT("cc_base_l_calftwist02"));
	static const FName FallbackRightBone(TEXT("cc_base_r_calftwist02"));
	static const FName FallbackLeftFoot(TEXT("foot_l"));
	static const FName FallbackRightFoot(TEXT("foot_r"));

	auto ResolveSocketOrBone = [&](FName Preferred, FName Fallback1, FName Fallback2, FVector& OutLoc) -> bool
	{
		if (!Preferred.IsNone() && MeshComp->DoesSocketExist(Preferred))
		{
			OutLoc = MeshComp->GetSocketLocation(Preferred);
			return true;
		}
		if (MeshComp->DoesSocketExist(Fallback1))
		{
			OutLoc = MeshComp->GetSocketLocation(Fallback1);
			return true;
		}
		if (MeshComp->DoesSocketExist(Fallback2))
		{
			OutLoc = MeshComp->GetSocketLocation(Fallback2);
			return true;
		}
		return false;
	};

	if (!ResolveSocketOrBone(StartSocketName, FallbackLeftBone, FallbackLeftFoot, OutStart))
	{
		return false;
	}
	if (!ResolveSocketOrBone(EndSocketName, FallbackRightBone, FallbackRightFoot, OutEnd))
	{
		return false;
	}

	const FVector CompScale = MeshComp->GetComponentScale().GetAbs();
	OutMeshScale = FMath::Max((CompScale.X + CompScale.Y + CompScale.Z) / 3.f, 0.001f);
	return true;
}

void UAnkleChainComponent::InitializeParticles(const FVector& StartPos, const FVector& EndPos, float EffectiveLength, float MinZ)
{
	const int32 ParticleCount = FMath::Max(NumLinks, 3) + 1;
	Particles.SetNum(ParticleCount);
	PrevParticles.SetNum(ParticleCount);

	const float DirectDist = FVector::Dist(StartPos, EndPos);
	const float Slack = FMath::Max(EffectiveLength - DirectDist, 0.f);
	// 정지 상태에서 자연스러운 U자 처짐 근사
	const float MidSag = FMath::Min(Slack * 0.45f, FMath::Max(MaxDropBelowAnkles, 1.f));

	for (int32 i = 0; i < ParticleCount; ++i)
	{
		const float Alpha = static_cast<float>(i) / static_cast<float>(ParticleCount - 1);
		FVector Pos = FMath::Lerp(StartPos, EndPos, Alpha);
		const float Arch = 4.f * Alpha * (1.f - Alpha);
		Pos.Z = FMath::Max(Pos.Z - MidSag * Arch, MinZ);
		Particles[i] = Pos;
		PrevParticles[i] = Pos;
	}

	Particles[0] = StartPos;
	PrevParticles[0] = StartPos;
	Particles.Last() = EndPos;
	PrevParticles.Last() = EndPos;
	PrevMidpoint = (StartPos + EndPos) * 0.5f;
	bParticlesInitialized = true;
}

void UAnkleChainComponent::StepVerlet(float DeltaTime, const FVector& StartPos, const FVector& EndPos, float EffectiveLength, float MinZ, float MaxZ)
{
	const int32 ParticleCount = Particles.Num();
	if (ParticleCount < 2)
	{
		return;
	}

	const float ClampedDt = FMath::Clamp(DeltaTime, 0.001f, 0.033f);
	const FVector GravityAccel(0.f, 0.f, -980.f * GravityScale);
	const FVector GravityDisp = GravityAccel * (ClampedDt * ClampedDt);

	// 캐릭터 전체 이동/낙하 변위만큼 이전 프레임을 따라오게 보정 (낙하 시 공기저항처럼 위로 솟구치는 현상 방지)
	const FVector CurrentMidpoint = (StartPos + EndPos) * 0.5f;
	const FVector AnchorDelta = CurrentMidpoint - PrevMidpoint;
	PrevMidpoint = CurrentMidpoint;
	const FVector CarryOffset = AnchorDelta * FMath::Clamp(CharacterMotionFollow, 0.f, 1.f);

	// 1. 내부 파티클 Verlet 적분
	for (int32 i = 1; i < ParticleCount - 1; ++i)
	{
		const FVector Current = Particles[i] + CarryOffset;
		const FVector Prev = PrevParticles[i] + CarryOffset;
		const FVector Velocity = (Current - Prev) * VelocityDamping;
		PrevParticles[i] = Current;
		Particles[i] = Current + Velocity + GravityDisp;
	}

	// 2. 거리 제약 반복 해결 (양끝 소켓 고정 + 상/하 높이 클램프)
	const float DirectDist = FVector::Dist(StartPos, EndPos);
	const float TargetTotalLen = FMath::Max(EffectiveLength, DirectDist);
	const float SegLen = TargetTotalLen / static_cast<float>(ParticleCount - 1);

	const int32 IterCount = FMath::Clamp(SolverIterations, 2, 32);
	for (int32 Iter = 0; Iter < IterCount; ++Iter)
	{
		Particles[0] = StartPos;
		Particles.Last() = EndPos;

		const bool bReverse = (Iter % 2 == 1);
		for (int32 Step = 0; Step < ParticleCount - 1; ++Step)
		{
			const int32 IdxA = bReverse ? (ParticleCount - 2 - Step) : Step;
			const int32 IdxB = IdxA + 1;

			FVector& PosA = Particles[IdxA];
			FVector& PosB = Particles[IdxB];
			const FVector Delta = PosB - PosA;
			const float Dist = Delta.Size();
			if (Dist < KINDA_SMALL_NUMBER)
			{
				continue;
			}

			const float Error = (Dist - SegLen) / Dist;
			const bool bPinA = (IdxA == 0);
			const bool bPinB = (IdxB == ParticleCount - 1);

			if (!bPinA && !bPinB)
			{
				const FVector Corr = Delta * (0.5f * Error);
				PosA += Corr;
				PosB -= Corr;
			}
			else if (bPinA && !bPinB)
			{
				PosB -= Delta * Error;
			}
			else if (!bPinA && bPinB)
			{
				PosA += Delta * Error;
			}
		}

		// 바닥 파묻힘 방지 + 발목 위로 솟구침 방지
		for (int32 i = 1; i < ParticleCount - 1; ++i)
		{
			Particles[i].Z = FMath::Clamp(Particles[i].Z, MinZ, MaxZ);
		}
	}

	Particles[0] = StartPos;
	PrevParticles[0] = StartPos;
	Particles.Last() = EndPos;
	PrevParticles.Last() = EndPos;
}

void UAnkleChainComponent::UpdateLinkInstances(float MeshScale)
{
	const int32 ParticleCount = Particles.Num();
	if (ParticleCount < 2 || !GetStaticMesh())
	{
		return;
	}

	// 전체 곡선 호 길이(Arc Length)를 측정해 고리가 고무줄처럼 늘어나지 않게 등간격 샘플링
	TArray<float> CumLen;
	CumLen.SetNum(ParticleCount);
	CumLen[0] = 0.f;
	for (int32 i = 1; i < ParticleCount; ++i)
	{
		CumLen[i] = CumLen[i - 1] + FVector::Dist(Particles[i - 1], Particles[i]);
	}
	const float TotalArcLen = CumLen.Last();
	const float NominalLen = FMath::Max(LinkNominalSpacing * LinkScale.X * MeshScale, 0.1f);

	int32 LinkCount = FMath::Max(NumLinks, 3);
	if (bAutoAddLinksWhenStretched && TotalArcLen > KINDA_SMALL_NUMBER)
	{
		const int32 NeededLinks = FMath::CeilToInt(TotalArcLen / (NominalLen * FMath::Max(MaxLinkStretchX, 1.f)));
		LinkCount = FMath::Clamp(FMath::Max(LinkCount, NeededLinks), 3, 100);
	}

	// 인스턴스 수 맞추기
	if (GetInstanceCount() != LinkCount)
	{
		ClearInstances();
		TArray<FTransform> InitialTransforms;
		InitialTransforms.Init(FTransform::Identity, LinkCount);
		AddInstances(InitialTransforms, false, true);
	}

	auto SampleCurve = [&](float Dist) -> FVector
	{
		if (TotalArcLen <= KINDA_SMALL_NUMBER || Dist <= 0.f)
		{
			return Particles[0];
		}
		if (Dist >= TotalArcLen)
		{
			return Particles.Last();
		}
		for (int32 i = 1; i < ParticleCount; ++i)
		{
			if (Dist <= CumLen[i])
			{
				const float Seg = CumLen[i] - CumLen[i - 1];
				const float T = (Seg > KINDA_SMALL_NUMBER) ? ((Dist - CumLen[i - 1]) / Seg) : 0.f;
				return FMath::Lerp(Particles[i - 1], Particles[i], T);
			}
		}
		return Particles.Last();
	};

	const float StepLen = TotalArcLen / static_cast<float>(LinkCount);
	const float StretchX = FMath::Clamp((StepLen > NominalLen) ? (StepLen / NominalLen) : 1.f, 1.f, FMath::Max(MaxLinkStretchX, 1.f));

	for (int32 i = 0; i < LinkCount; ++i)
	{
		const FVector PosA = SampleCurve(StepLen * static_cast<float>(i));
		const FVector PosB = SampleCurve(StepLen * static_cast<float>(i + 1));
		const FVector Mid = (PosA + PosB) * 0.5f;
		const FVector Diff = PosB - PosA;
		const float SegLen = Diff.Size();
		const FVector Dir = SegLen > KINDA_SMALL_NUMBER ? (Diff / SegLen) : FVector::ForwardVector;

		const FVector UpHint = (FMath::Abs(FVector::DotProduct(Dir, FVector::UpVector)) > 0.95f)
			? FVector::ForwardVector
			: FVector::UpVector;

		const FQuat BaseRot = FRotationMatrix::MakeFromXZ(Dir, UpHint).ToQuat();
		const float RollDeg = (i % 2 == 0) ? 0.f : LinkRollAlternation;
		const FQuat RollQuat(FVector::ForwardVector, FMath::DegreesToRadians(RollDeg));
		const FQuat FinalRot = BaseRot * RollQuat;

		const FVector FinalScale(
			LinkScale.X * MeshScale * StretchX,
			LinkScale.Y * MeshScale,
			LinkScale.Z * MeshScale
		);

		const FTransform WorldXf(FinalRot, Mid, FinalScale);
		UpdateInstanceTransform(i, WorldXf, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ false, /*bTeleport*/ true);
	}

	MarkRenderStateDirty();
}

void UAnkleChainComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (GetWorld() && !GetWorld()->IsGameWorld() && !bUpdateInEditor)
	{
		return;
	}

	USkeletalMeshComponent* MeshComp = ResolveTargetMesh();
	if (!MeshComp)
	{
		return;
	}

	// 1인칭 전환(bOwnerNoSee) 및 숨김 상태 자동 동기화
	if (bOwnerNoSee != MeshComp->bOwnerNoSee)
	{
		SetOwnerNoSee(MeshComp->bOwnerNoSee);
	}

	FVector StartPos = FVector::ZeroVector;
	FVector EndPos = FVector::ZeroVector;
	float MeshScale = 1.f;
	if (!GetEndpointsWorld(MeshComp, StartPos, EndPos, MeshScale))
	{
		return;
	}

	const int32 DesiredParticleCount = FMath::Max(NumLinks, 3) + 1;
	const float EffectiveLength = ChainLength * MeshScale;
	const float MinZ = FMath::Min(StartPos.Z, EndPos.Z) - (MaxDropBelowAnkles * MeshScale);
	const float MaxZ = FMath::Max(StartPos.Z, EndPos.Z);

	const bool bNeedReset =
		!bParticlesInitialized ||
		Particles.Num() != DesiredParticleCount ||
		FVector::DistSquared(StartPos, Particles[0]) > FMath::Square(TeleportResetDistance) ||
		FVector::DistSquared(EndPos, Particles.Last()) > FMath::Square(TeleportResetDistance);

	if (bNeedReset)
	{
		InitializeParticles(StartPos, EndPos, EffectiveLength, MinZ);
		// 초기 안정화를 위해 정적 이완 몇 회 수행
		for (int32 Warmup = 0; Warmup < 4; ++Warmup)
		{
			StepVerlet(0.016f, StartPos, EndPos, EffectiveLength, MinZ, MaxZ);
		}
	}
	else
	{
		StepVerlet(DeltaTime, StartPos, EndPos, EffectiveLength, MinZ, MaxZ);
	}

	UpdateLinkInstances(MeshScale);
}
