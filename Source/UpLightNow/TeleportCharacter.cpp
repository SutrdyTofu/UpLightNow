// TeleportCharacter.cpp

#include "TeleportCharacter.h"
#include "BeamMirror.h"
#include "BeamPortal.h"
#include "BeamTraveler.h"
#include "NoBeamZone.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputMappingContext.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

ATeleportCharacter::ATeleportCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// 오버더숄더: 캐릭터는 카메라 yaw를 따라 회전
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	MoveComp->bOrientRotationToMovement = false;
	MoveComp->bUseControllerDesiredRotation = true;
	MoveComp->RotationRate = FRotator(0.f, 540.f, 0.f);
	MoveComp->JumpZVelocity = 0.f; // 점프 없음

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 300.f;
	CameraBoom->SocketOffset = FVector(0.f, 0.f, 60.f);
	CameraBoom->bUsePawnControlRotation = true;
	// 순간이동 후 카메라가 휙 따라오도록 약한 랙
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 20.f;
	CameraBoom->CameraLagMaxDistance = 400.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
}

void ATeleportCharacter::BeginPlay()
{
	Super::BeginPlay();

	StartTransform = GetActorTransform();

	if (CameraBoom)
	{
		DefaultArmLength = CameraBoom->TargetArmLength;
		DefaultTargetOffset = CameraBoom->TargetOffset;
		DefaultSocketOffset = CameraBoom->SocketOffset;
	}

}

void ATeleportCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				if (DefaultMappingContext)
				{
					Subsystem->AddMappingContext(DefaultMappingContext, 0);
				}
				else
				{
					UE_LOG(LogTemp, Warning, TEXT("DefaultMappingContext is not set on %s"), *GetName());
				}
			}
		}

		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->ViewPitchMin = CameraPitchMin;
			PC->PlayerCameraManager->ViewPitchMax = CameraPitchMax;
		}
	}
}

void ATeleportCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateCameraByPitch();

	// 낙하 소리용: 공중에 있는 동안 가장 높았던 지점 기록
	if (bTrackingFall)
	{
		FallPeakZ = FMath::Max(FallPeakZ, GetActorLocation().Z);
	}

	// 발소리: 땅 위에서 걸은 거리가 FootstepInterval을 넘을 때마다 발밑에서 재생
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (FootstepSound)
	{
		const float Speed2D = GetVelocity().Size2D();
		if (MoveComp && MoveComp->IsMovingOnGround() && !IsHidden() && Speed2D >= FootstepMinSpeed)
		{
			FootstepDistanceAcc += Speed2D * DeltaTime;
			if (FootstepDistanceAcc >= FootstepInterval)
			{
				FootstepDistanceAcc = 0.f;
				const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
				UGameplayStatics::PlaySoundAtLocation(this, FootstepSound, Feet);
			}
		}
		else
		{
			// 멈췄다가 다시 걸을 때 첫 발소리가 금방 나도록
			FootstepDistanceAcc = FootstepInterval * 0.6f;
		}
	}

	// 낙하 중 쇠고랑 소리: 반드시 낙하(MOVE_Falling) 상태이면서 하강 속도가 기준 이상일 때만 재생 (지면 걷기와 절대 겹치지 않음)
	if (FallingChainSound)
	{
		const float DownwardSpeed = -GetVelocity().Z;
		if (MoveComp && MoveComp->IsFalling() && !IsHidden() && DownwardSpeed >= FallingChainMinSpeed)
		{
			FallingChainTimeAcc += DeltaTime;
			if (FallingChainTimeAcc >= FallingChainInterval)
			{
				FallingChainTimeAcc = 0.f;
				const FVector FeetOffset(0.f, 0.f, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
				UGameplayStatics::SpawnSoundAttached(
					FallingChainSound,
					GetRootComponent(),
					NAME_None,
					FeetOffset,
					EAttachLocation::KeepRelativeOffset,
					/*bStopWhenAttachedToDestroyed*/ true
				);
			}
		}
		else
		{
			// 기준 낙하 속도에 도달하는 순간 바로 첫 쇠고랑 소리가 나도록 준비
			FallingChainTimeAcc = FallingChainInterval;
		}
	}

	// 긴급 탈출 키 (Enhanced Input 매핑 없이 동작)
	if (EmergencyEscapeKey.IsValid())
	{
		if (const APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (PC->WasInputKeyJustPressed(EmergencyEscapeKey))
			{
				EmergencyEscape();
			}
		}
	}

	if (bCharging)
	{
		HoldTime = FMath::Min(HoldTime + DeltaTime, MaxHoldTime);
		OnChargeUpdated(GetChargeAlpha());
	}

	// 1단계: 파티클이 나오는 동안 캐릭터가 점점 작아짐
	if (bShrinking)
	{
		ShrinkElapsed += DeltaTime;
		const float Alpha = VanishDuration > KINDA_SMALL_NUMBER ? FMath::Clamp(ShrinkElapsed / VanishDuration, 0.f, 1.f) : 1.f;
		SetMeshShrinkAlpha(Alpha);
	}
}

void ATeleportCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (MoveAction)
		{
			EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ATeleportCharacter::Move);
		}
		if (LookAction)
		{
			EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &ATeleportCharacter::Look);
		}
		if (ChargeAction)
		{
			EIC->BindAction(ChargeAction, ETriggerEvent::Started, this, &ATeleportCharacter::StartCharge);
			EIC->BindAction(ChargeAction, ETriggerEvent::Completed, this, &ATeleportCharacter::ReleaseCharge);
		}
	}
}

// ============================ 입력 ============================

void ATeleportCharacter::Move(const FInputActionValue& Value)
{
	if (!Controller)
	{
		return;
	}

	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
	const FRotationMatrix RotMatrix(YawRotation);

	AddMovementInput(RotMatrix.GetUnitAxis(EAxis::X), Axis.Y); // W/S
	AddMovementInput(RotMatrix.GetUnitAxis(EAxis::Y), Axis.X); // D/A
}

void ATeleportCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

void ATeleportCharacter::StartCharge()
{
	if (!bCanFire || bTeleportPending )
	{
		return;
	}

	bCharging = true;
	HoldTime = 0.f;
	OnChargeStarted();
}

void ATeleportCharacter::ReleaseCharge()
{
	if (!bCharging)
	{
		return;
	}

	bCharging = false;
	const float Length = GetBeamLengthFromHold();
	HoldTime = 0.f;

	FireBeam(Length);
}

// ============================ 길이 / 방향 ============================

float ATeleportCharacter::GetChargeAlpha() const
{
	return MaxHoldTime > KINDA_SMALL_NUMBER ? FMath::Clamp(HoldTime / MaxHoldTime, 0.f, 1.f) : 1.f;
}

float ATeleportCharacter::GetBeamLengthFromHold() const
{
	const float Alpha = GetChargeAlpha();
	const float Curved = ChargeCurve ? FMath::Clamp(ChargeCurve->GetFloatValue(Alpha), 0.f, 1.f) : Alpha;
	// 반사 강화 중에는 최대 길이가 BoostBeamLength로 늘어남
	const float MaxLength = bReflectBoostPending ? BoostBeamLength : MaxBeamLength;
	return FMath::Lerp(MinBeamLength, MaxLength, Curved);
}

FVector ATeleportCharacter::GetAimDirection() const
{
	const FVector ControlDir = GetControlRotation().Vector();

	if (!bUseCameraAimCorrection || !FollowCamera || !CameraBoom)
	{
		return ControlDir;
	}

	// 카메라 중앙이 가리키는 지점을 구하고, 캐릭터에서 그 지점을 향해 발사
	const FVector CamFwd = FollowCamera->GetForwardVector();
	const FVector TraceStart = FollowCamera->GetComponentLocation() + CamFwd * CameraBoom->TargetArmLength;
	const FVector TraceEnd = TraceStart + CamFwd * (FMath::Max(MaxBeamLength, bReflectBoostPending ? BoostBeamLength : 0.f) * 2.f);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BeamAim), false, this);
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, BeamTraceChannel, Params);

	const FVector AimPoint = bHit ? Hit.ImpactPoint : TraceEnd;
	const FVector SocketLoc = GetMesh()->GetSocketLocation(FName("lightstart"));
	const FVector ToAim = AimPoint - SocketLoc;

	// 조준점이 너무 가까우면 방향이 불안정하므로 컨트롤 방향 사용
	if (ToAim.SizeSquared() < FMath::Square(100.f))
	{
		return ControlDir;
	}
	return ToAim.GetSafeNormal();
}

bool ATeleportCharacter::IsMirror(const AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}
	return Actor->ActorHasTag(MirrorTag)
		|| Actor->GetClass()->ImplementsInterface(UBeamMirror::StaticClass());
}

bool ATeleportCharacter::IsGlass(const AActor* Actor) const
{
	return Actor && Actor->ActorHasTag(GlassTag);
}

// ============================ 빔 경로 ============================

bool ATeleportCharacter::ComputeBeamPath(float TotalLength, TArray<TArray<FVector>>& OutSections, FVector& OutDestination) const
{
	OutSections.Reset();

	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const float CapsuleRadius = Capsule->GetScaledCapsuleRadius();
	const float CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();

	// 빛 판정: BeamTraceRadius > 0 이면 그 크기의 구체, 아니면 캐릭터 캡슐
	const bool bThinTrace = BeamTraceRadius > 0.f;
	const float TraceRadius = bThinTrace ? BeamTraceRadius : CapsuleRadius;
	const FCollisionShape Shape = bThinTrace
		? FCollisionShape::MakeSphere(BeamTraceRadius)
		: FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight);
	// 얇은 판정은 복합 콜리전(실제 메시 면)으로 검사: 단순 콜리전(상자/볼록 덩어리) 사이 틈으로 빛이 새지 않게
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BeamSweep), /*bTraceComplex*/ bThinTrace, this);

	FVector Start = GetMesh()->GetSocketLocation(FName("lightstart"));
	FVector Dir = GetAimDirection();
	float Remaining = TotalLength;
	PathExitPortal.Reset();

	OutSections.AddDefaulted_GetRef().Add(Start);

	int32 GlassPassCount = 0;
	int32 ReflectionCount = 0;
	int32 PortalPassCount = 0;
	int32 DepenetrationCount = 0;

	// 방금 반사한 거울 / 빠져나온 출구 포탈. 다음 스윕이 그 자리에서 바로 다시 걸리지 않도록 그 한 구간에서만 무시
	// (스치듯 비스듬히 반사할 때 거울과 겹친 채로 시작해서 빛줄기가 멈추는 것 방지)
	const AActor* IgnoreOnNextSegment = nullptr;

	// 방금 빠져나온 출구 포탈. 다른 포탈을 새로 지나기 전까지 이 포탈만 계속 무시 (다른 포탈/거울은 그대로 동작)
	// (출구에서 나온 빛이 거울 등에 꺾여 같은 출구로 바로 되돌아 들어가는 것 방지)
	const AActor* LastExitPortal = nullptr;

	// 경로 계산 종료 시 목적지 확정. 빛줄기 끝이 목적지
	auto Finish = [&]() -> bool
	{
		// 시작점 하나뿐이면 이동할 곳이 없음
		if (OutSections.Num() == 1 && OutSections[0].Num() < 2)
		{
			return false;
		}
		OutDestination = OutSections.Last().Last();

		// 얇은 판정: 빛줄기 끝(구체 중심)에는 캐릭터 캡슐이 안 들어갈 수 있음 (바닥·벽·좁은 틈).
		// 빛이 지나온 경로를 거꾸로 10cm씩 되짚으며, 캡슐이 들어가는 가장 끝쪽 자리를 도착 지점으로 정함
		// (각 지점에서 바닥에 파묻힌 경우를 위해 조금씩 위로도 확인). 빛줄기 연출의 끝은 실제로 닿은 곳 그대로.
		// 이렇게 하면 도착할 때 빈자리를 못 찾아 출발 위치로 되돌아가는 일이 거의 없음
		if (bThinTrace)
		{
			const FCollisionShape CapsuleShape = FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight);
			FCollisionQueryParams OverlapParams(SCENE_QUERY_STAT(BeamLandingSearch), false, this);
			FCollisionResponseParams ResponseParams;
			Capsule->InitSweepCollisionParams(OverlapParams, ResponseParams);
			const ECollisionChannel PawnChannel = Capsule->GetCollisionObjectType();

			auto IsFree = [&](const FVector& Pos) -> bool
			{
				return !GetWorld()->OverlapBlockingTestByChannel(Pos, FQuat::Identity, PawnChannel, CapsuleShape, OverlapParams, ResponseParams);
			};
			auto TryAt = [&](const FVector& Pos, FVector& OutPos) -> bool
			{
				if (IsFree(Pos))
				{
					OutPos = Pos;
					return true;
				}
				for (float Up = 10.f; Up <= CapsuleHalfHeight + 10.f; Up += 10.f)
				{
					const FVector Raised = Pos + FVector::UpVector * Up;
					if (IsFree(Raised) && !GetWorld()->LineTraceTestByChannel(Pos, Raised, PawnChannel, OverlapParams, ResponseParams))
					{
						OutPos = Raised;
						return true;
					}
				}
				return false;
			};

			constexpr float SearchStep = 10.f;
			constexpr float MaxSearchBack = 3000.f;   // 너무 먼 곳까지는 되짚지 않음
			float Walked = 0.f;
			bool bFound = false;
			FVector Found = OutDestination;

			for (int32 s = OutSections.Num() - 1; s >= 0 && !bFound && Walked <= MaxSearchBack; --s)
			{
				const TArray<FVector>& Sec = OutSections[s];
				for (int32 i = Sec.Num() - 1; i >= 1 && !bFound && Walked <= MaxSearchBack; --i)
				{
					const FVector A = Sec[i];
					const FVector B = Sec[i - 1];
					const float Len = FVector::Dist(A, B);
					const FVector Step = Len > KINDA_SMALL_NUMBER ? (B - A) / Len : FVector::ZeroVector;
					for (float D = 0.f; D <= Len && Walked <= MaxSearchBack; D += SearchStep, Walked += SearchStep)
					{
						if (TryAt(A + Step * D, Found))
						{
							bFound = true;
							break;
						}
					}
				}
			}

			if (bFound)
			{
				OutDestination = Found;
			}
		}

		// 유리를 지났다면 도착한 캡슐이 유리와 겹칠 수 있으므로 빈 자리로 보정
		if (GlassPassCount > 0)
		{
			OutDestination = ResolveLandingOverlap(OutDestination, Dir, Params);
		}
		return true;
	};

	// 시작 겹침을 밀어내는 최대 횟수 (계단 모서리 + 벽처럼 여러 개와 겹친 경우 대비)
	constexpr int32 MaxStartDepenetrationCount = 4;

	// 매 반복마다 return 하거나, 반사/포탈/겹침 보정 횟수 중 하나가 늘어나므로 무한 루프 없음
	while (Remaining > KINDA_SMALL_NUMBER)
	{
		const FVector End = Start + Dir * Remaining;

		FCollisionQueryParams SegmentParams = Params;
		if (IgnoreOnNextSegment)
		{
			SegmentParams.AddIgnoredActor(IgnoreOnNextSegment);
		}
		if (LastExitPortal)
		{
			SegmentParams.AddIgnoredActor(LastExitPortal);
		}

		FHitResult Hit;
		bool bHit = GetWorld()->SweepSingleByChannel(
			Hit, Start, End, FQuat::Identity, BeamTraceChannel, Shape, SegmentParams);

		// 유리: 무시 목록에 넣고 같은 구간을 다시 스윕 → 빛줄기와 플레이어 모두 유리 건너편으로 진행
		// (반사 횟수는 소모하지 않음. MaxGlassPassCount를 넘으면 그 유리는 벽처럼 취급)
		while (bHit && IsGlass(Hit.GetActor()) && GlassPassCount < MaxGlassPassCount)
		{
			Params.AddIgnoredActor(Hit.GetActor());
			SegmentParams.AddIgnoredActor(Hit.GetActor());
			++GlassPassCount;

			bHit = GetWorld()->SweepSingleByChannel(
				Hit, Start, End, FQuat::Identity, BeamTraceChannel, Shape, SegmentParams);
		}

		// 거울(Mirror 태그)과 BeamSolid 태그 오브젝트는 두꺼운 구체(캐릭터 캡슐 반지름)로 한 번 더 검사.
		// 얇은 판자를 여러 장 겹쳐 만든 거울 벽(SM_Mirror_Hole 등)의 판자 사이 틈으로 얇은 빛이 새는 것 방지.
		// 단순 콜리전 기준이며, 거울보다 먼저 다른 물체(바닥 등)에 걸리면 이 검사는 적용하지 않음 (바닥 근처로 쏠 때 막히지 않게)
		if (bThinTrace)
		{
			static const FName BeamSolidTag(TEXT("BeamSolid"));
			FCollisionQueryParams SolidParams = SegmentParams;
			SolidParams.bTraceComplex = false;
			TArray<FHitResult> SolidHits;
			GetWorld()->SweepMultiByChannel(SolidHits, Start, End, FQuat::Identity, BeamTraceChannel,
				FCollisionShape::MakeSphere(CapsuleRadius), SolidParams);
			for (const FHitResult& SolidHit : SolidHits)
			{
				if (!SolidHit.bBlockingHit || SolidHit.bStartPenetrating)
				{
					continue;
				}
				const AActor* SolidActor = SolidHit.GetActor();
				if (SolidActor && (IsMirror(SolidActor) || SolidActor->ActorHasTag(BeamSolidTag)))
				{
					if (!bHit || SolidHit.Time < Hit.Time)
					{
						Hit = SolidHit;
						bHit = true;
					}
				}
				break;
			}
		}

		if (!bHit)
		{
			// 아무것도 안 맞음: 이 구간의 끝(최대 길이 지점)이 빛줄기 끝
			OutSections.Last().Add(End);
			return Finish();
		}

		// 이미 겹친 상태에서 시작한 스윕
		// 계단·풀·발판처럼 시작 캡슐 아랫부분이 살짝 파묻힌 경우, 겹침에서 밀려나는 방향으로 시작점을 옮겨 다시 스윕
		// (벽에 붙어서 쏘면 뒤로 밀려나서 바로 벽에 맞으므로 벽을 뚫지는 않음)
		if (Hit.bStartPenetrating)
		{
			if (DepenetrationCount < MaxStartDepenetrationCount && !Hit.Normal.IsNearlyZero())
			{
				++DepenetrationCount;
				Start += Hit.Normal * (Hit.PenetrationDepth + ReflectionStartOffset);
				continue;
			}
			return Finish();
		}

		// 스윕의 Hit.Location은 "판정 구체(또는 캡슐) 중심이 멈춘 위치" = 빛줄기 끝
		OutSections.Last().Add(Hit.Location);
		Remaining -= Hit.Distance;
		IgnoreOnNextSegment = nullptr;

		// 포탈: 짝 포탈의 같은 위치로 옮겨서 남은 길이만큼 계속 진행 (반사 횟수는 소모하지 않음)
		// 짝이 없거나 MaxPortalPassCount를 넘으면 벽처럼 취급
		if (const ABeamPortal* Portal = Cast<ABeamPortal>(Hit.GetActor()))
		{
			const ABeamPortal* ExitPortal = Portal->GetLinkedPortal();
			if (!ExitPortal || PortalPassCount >= MaxPortalPassCount)
			{
				return Finish();
			}

			++PortalPassCount;
			const FVector ExitPoint = Portal->TransformPointToLinked(Hit.Location);
			Dir = Portal->TransformDirectionToLinked(Dir);
			IgnoreOnNextSegment = ExitPortal;
			LastExitPortal = ExitPortal;
			PathExitPortal = ExitPortal;
			PathExitDir = Dir;

			// 출구에서 새 구간 시작 (입구-출구 사이는 연출에서 잇지 않음)
			OutSections.AddDefaulted_GetRef().Add(ExitPoint);

			// 캡슐 중심이 출구 포탈 면 위에 있으면 포탈 뒤 벽과 겹칠 수 있으므로, 캡슐 반지름만큼 앞으로 띄워서 스윕 시작
			const float ExitOffset = TraceRadius + ReflectionStartOffset;
			Start = ExitPoint + Dir * ExitOffset;
			Remaining -= ExitOffset;
			continue;
		}

		// 벽이거나 반사 횟수를 다 썼다면 여기서 종료
		const int32 ReflectionLimit = bReflectBoostPending ? BoostMaxReflections
			: (bRefillLengthOnReflection ? RefillModeSafetyMaxReflections : MaxReflections);
		if (ReflectionCount >= ReflectionLimit || !IsMirror(Hit.GetActor()))
		{
			return Finish();
		}

		// 거울: 반사 후 다음 구간 진행
		++ReflectionCount;
		if (bReflectBoostPending)
		{
			// 반사 강화: 반사마다 강화된 최대 길이만큼 다시 진행
			Remaining = BoostBeamLength;
		}
		else if (bRefillLengthOnReflection)
		{
			// 거울 충전 모드: 처음 충전한 길이만큼 다시 진행
			Remaining = TotalLength;
		}
		else if (!bUseRemainingLengthAfterReflection)
		{
			Remaining = ReflectedBeamLength;
		}
		Dir = FMath::GetReflectionVector(Dir, Hit.ImpactNormal).GetSafeNormal();
		Start = Hit.Location + Hit.ImpactNormal * ReflectionStartOffset;
		IgnoreOnNextSegment = Hit.GetActor();
	}

	return Finish();
}

FVector ATeleportCharacter::ResolveLandingOverlap(const FVector& Destination, const FVector& Dir, const FCollisionQueryParams& BeamParams) const
{
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());

	// 캐릭터 캡슐 기준 콜리전으로 검사 (유리는 걷기를 막으므로 여기서는 장애물로 잡힘)
	FCollisionQueryParams OverlapParams(SCENE_QUERY_STAT(LandingOverlap), false, this);
	FCollisionResponseParams ResponseParams;
	Capsule->InitSweepCollisionParams(OverlapParams, ResponseParams);
	const ECollisionChannel PawnChannel = Capsule->GetCollisionObjectType();

	auto IsFree = [&](const FVector& Pos) -> bool
	{
		return !GetWorld()->OverlapBlockingTestByChannel(Pos, FQuat::Identity, PawnChannel, Shape, OverlapParams, ResponseParams);
	};

	if (IsFree(Destination))
	{
		return Destination;
	}

	const FVector Forward = Dir.GetSafeNormal();
	const float Step = FMath::Max(GlassLandingSearchStep, 1.f);

	// 1) 유리 건너편(빛줄기 진행 방향)으로 찾기
	//    벽 너머로 빠져나가지 않도록, 도착 지점에서 후보 지점까지 빔 채널로 막힘 없이 이어지는 곳만 허용
	for (float Distance = Step; Distance <= GlassLandingSearchDistance; Distance += Step)
	{
		const FVector Candidate = Destination + Forward * Distance;

		if (GetWorld()->SweepTestByChannel(Destination, Candidate, FQuat::Identity, BeamTraceChannel, Shape, BeamParams))
		{
			break; // 앞이 벽 등으로 막힘
		}
		if (IsFree(Candidate))
		{
			return Candidate;
		}
	}

	// 2) 앞이 막혀 있으면 반대 방향(유리 앞쪽)으로 찾기
	for (float Distance = Step; Distance <= GlassLandingSearchDistance; Distance += Step)
	{
		const FVector Candidate = Destination - Forward * Distance;
		if (IsFree(Candidate))
		{
			return Candidate;
		}
	}

	// 빈 자리를 못 찾으면 원래 지점 (캐릭터 무브먼트가 겹침을 스스로 풀어 줌)
	return Destination;
}

// ============================ 발사 / 순간이동 ============================

void ATeleportCharacter::FireBeam(float BeamLength)
{
	// 빛 발사 금지 구역 안: 발사하지 않고 파티클만 (반사 강화는 소모하지 않음)
	if (const ANoBeamZone* NoBeamZone = ANoBeamZone::FindZoneContaining(this))
	{
		NoBeamZone->PlayFizzle(GetActorLocation());
		return;
	}

	TArray<TArray<FVector>> Sections;
	FVector Destination = FVector::ZeroVector;

	if (!ComputeBeamPath(BeamLength, Sections, Destination))
	{
		return;
	}

	// 반사 강화는 빛 발사 한 번에만 적용
	bCurrentShotBoosted = bReflectBoostPending;
	bReflectBoostPending = false;

	// 긴급 탈출 지점: 이번 빛줄기가 포탈을 지났다면 마지막 출구 포탈로 갱신
	if (PathExitPortal.IsValid())
	{
		LastEscapePortal = PathExitPortal;
		LastEscapeDir = PathExitDir;
	}

	bCanFire = false;
	PendingDestination = Destination;
	bTeleportPending = true;

	OnBeamFired(BeamLength, PendingDestination);
	if (FireSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FireSound, GetActorLocation());
	}

	// 이동 연출: 사라짐 → 빛 폰 이동 → 나타남 (빛줄기를 한 번에 그리지 않고 빛 폰이 경로를 직접 날아감)
	if (bUseBeamTravel)
	{
		StartBeamTravel(Sections);
		return;
	}

	SpawnBeamFX(Sections);

	if (TeleportDelay > KINDA_SMALL_NUMBER)
	{
		GetWorldTimerManager().SetTimer(TeleportTimer, this, &ATeleportCharacter::ExecuteTeleport, TeleportDelay, false);
	}
	else
	{
		ExecuteTeleport();
	}
}

void ATeleportCharacter::SpawnBeamFX(const TArray<TArray<FVector>>& Sections) const
{
	if (BeamFX)
	{
		for (const TArray<FVector>& Points : Sections)
		{
			// 점이 하나뿐인 구간(포탈 출구에서 바로 막힌 경우 등)은 그릴 것이 없음
			if (Points.Num() < 2)
			{
				continue;
			}

			UNiagaraComponent* Comp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), BeamFX, Points[0]);
			if (Comp)
			{
				UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayPosition(Comp, BeamPointsParamName, Points);
			}
		}
	}
	else if (bDrawDebugBeam)
	{
		// 청록: 처음 쏜 구간 / 노랑: 반사·포탈 이후 구간
		bool bFirstSegment = true;
		for (const TArray<FVector>& Points : Sections)
		{
			for (int32 i = 0; i + 1 < Points.Num(); ++i)
			{
				DrawDebugLine(GetWorld(), Points[i], Points[i + 1], bFirstSegment ? FColor::Cyan : FColor::Yellow, false, 1.0f, 0, 4.f);
				bFirstSegment = false;
			}
		}
		// 초록 구: 실제 순간이동 목적지
		DrawDebugSphere(GetWorld(), PendingDestination, 25.f, 12, FColor::Green, false, 1.0f);
	}
}

bool ATeleportCharacter::EmergencyEscape()
{
	const AActor* Portal = LastEscapePortal.Get();
	UWorld* World = GetWorld();
	if (!Portal || !World || bTeleportPending)
	{
		return false;
	}
	if (World->GetTimeSeconds() - LastEscapeTime < EscapeCooldown)
	{
		return false;
	}
	LastEscapeTime = World->GetTimeSeconds();

	// 빛이 포탈을 빠져나간 쪽 면 앞에 도착
	FVector Facing = Portal->GetActorForwardVector();
	if (FVector::DotProduct(Facing, LastEscapeDir) < 0.f)
	{
		Facing = -Facing;
	}
	const FVector Desired = Portal->GetActorLocation() + Facing * EscapeArrivalOffset;
	const FVector Landing = FindSafeLandingSpot(Desired, Desired);

	// 충전 중이던 빛은 취소
	bCharging = false;
	HoldTime = 0.f;

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	MoveComp->StopMovementImmediately();
	SetActorLocation(Landing, false, nullptr, ETeleportType::TeleportPhysics);
	FallPeakZ = Landing.Z;   // 순간이동한 높이부터 낙하 높이를 다시 잼
	MoveComp->SetMovementMode(MOVE_Falling);

	// 포탈을 등지고 나가는 방향을 바라보게
	if (AController* PC = GetController())
	{
		FRotator ControlRot = PC->GetControlRotation();
		ControlRot.Yaw = Facing.Rotation().Yaw;
		PC->SetControlRotation(ControlRot);
	}

	OnEmergencyEscape(Landing);
	return true;
}

void ATeleportCharacter::ExecuteTeleport()
{
	bTeleportPending = false;

	// 끼임 방지: 경로 계산 이후 시간이 흘렀으므로(빛 폰 이동 등) 도착 직전에 한 번 더 빈 자리 확인
	const FVector Fallback = bUseBeamTravel ? TravelStartLocation : GetActorLocation();
	const FVector Landing = FindSafeLandingSpot(PendingDestination, Fallback);

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	MoveComp->StopMovementImmediately();

	SetActorLocation(Landing, false, nullptr, ETeleportType::TeleportPhysics);
	FallPeakZ = Landing.Z;   // 순간이동한 높이부터 낙하 높이를 다시 잼

	// 빛 이동 연출로 숨겨 둔 캐릭터 복구 (일반 모드에서는 이미 보이는 상태라 영향 없음)
	bShrinking = false;
	RestoreMeshScale();
	SetActorEnableCollision(true);
	SetActorHiddenInGame(false);
	if (ArriveSound && !bArriveSoundScheduled)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ArriveSound, Landing, 1.f, 1.f, ArriveSoundStartTime);
	}
	bArriveSoundScheduled = false;

	// 허공에 도착했다면 중력으로 낙하, 바닥이면 다음 틱에 착지 처리
	MoveComp->SetMovementMode(MOVE_Falling);

	// 5) 캐릭터 나타남. 빛 이동 모드에서는 파티클이 도착 순간(FinishBeamTravel)에 이미 나왔으므로 일반 모드에서만
	ActiveTraveler = nullptr;
	if (AppearFX && !bUseBeamTravel)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), AppearFX, Landing, GetActorRotation());
	}

	// 카메라를 빛 폰에서 캐릭터로 되돌림
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->GetViewTarget() != this)
		{
			PC->SetViewTargetWithBlend(this, CameraBlendTime);
		}
	}

	OnTeleported();
}

// ============================ 빛 이동 연출 ============================

void ATeleportCharacter::StartBeamTravel(const TArray<TArray<FVector>>& Sections)
{
	GetWorldTimerManager().ClearTimer(ArriveSoundTimer);
	bArriveSoundScheduled = false;

	TravelStartLocation = GetActorLocation();
	PendingTravelSections = Sections;

	// 1) 캐릭터에서 노란 빛 파티클이 나오기 시작 (이 동안 제자리에 멈춤)
	//    캐릭터에 붙이면 숨길 때 같이 숨겨지므로 그 자리에 생성
	if (VanishFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), VanishFX, GetActorLocation(), GetActorRotation());
	}

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	MoveComp->StopMovementImmediately();
	MoveComp->DisableMovement();

	// 파티클과 동시에 캐릭터가 작아지기 시작 (Tick에서 VanishDuration 동안 진행)
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (!bMeshScaleSaved)
		{
			MeshBaseScale = MeshComp->GetRelativeScale3D();
			MeshBaseLocation = MeshComp->GetRelativeLocation();
			bMeshScaleSaved = true;
		}
		ShrinkElapsed = 0.f;
		bShrinking = true;
	}
	OnVanishStarted();

	if (VanishDuration > KINDA_SMALL_NUMBER)
	{
		GetWorldTimerManager().SetTimer(TravelPhaseTimer, this, &ATeleportCharacter::BeginTravelAfterVanish, VanishDuration, false);
	}
	else
	{
		BeginTravelAfterVanish();
	}
}

void ATeleportCharacter::BeginTravelAfterVanish()
{
	UWorld* World = GetWorld();
	const TArray<TArray<FVector>> Sections = MoveTemp(PendingTravelSections);
	PendingTravelSections.Reset();

	// 캐릭터 사라짐 (이동 중에는 부딪히지 않음)
	bShrinking = false;
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	OnVanished();

	// 2) 캐릭터 자리(빛줄기 시작점)에 빛 폰 생성
	const FVector SpawnLocation = (Sections.Num() > 0 && Sections[0].Num() > 0) ? Sections[0][0] : GetActorLocation();
	UClass* TravelerClass = BeamTravelerClass ? BeamTravelerClass.Get() : ABeamTraveler::StaticClass();

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ABeamTraveler* Traveler = World ? World->SpawnActor<ABeamTraveler>(TravelerClass, SpawnLocation, GetActorRotation(), SpawnParams) : nullptr;
	if (!Traveler)
	{
		// 빛 폰을 못 만들면 연출 없이 바로 도착
		ExecuteTeleport();
		return;
	}

	if (TravelTrailFX)
	{
		Traveler->TrailSystem = TravelTrailFX;
	}
	if (TravelEndFX)
	{
		Traveler->FinishSystem = TravelEndFX;
	}
	Traveler->FollowController = GetController();
	Traveler->OnFinished.BindUObject(this, &ATeleportCharacter::FinishBeamTravel);
	ActiveTraveler = Traveler;

	// 카메라가 빛 폰을 따라감
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetViewTargetWithBlend(Traveler, CameraBlendTime);
	}

	// 3) 미리 계산한 경로를 따라 이동. 끝에 도착하면 FinishBeamTravel
	const float TravelSpeed = bCurrentShotBoosted ? BoostTravelSpeed : BeamTravelSpeed;

	// ArriveSoundDelay가 음수면 빛 폰이 도착하기 |ArriveSoundDelay|초 전에 미리 재생
	if (ArriveSound && ArriveSoundDelay < -KINDA_SMALL_NUMBER)
	{
		float TotalDist = 0.f;
		for (const TArray<FVector>& Section : Sections)
		{
			for (int32 i = 1; i < Section.Num(); ++i)
			{
				TotalDist += FVector::Dist(Section[i - 1], Section[i]);
			}
		}
		const float EffectiveSpeed = TravelSpeed > KINDA_SMALL_NUMBER ? TravelSpeed : 3000.f;
		const float TriggerDelay = (TotalDist / EffectiveSpeed) + ArriveSoundDelay;

		bArriveSoundScheduled = true;
		PendingArriveSoundLocation = (Sections.Num() > 0 && Sections.Last().Num() > 0) ? Sections.Last().Last() : PendingDestination;
		if (TriggerDelay > KINDA_SMALL_NUMBER)
		{
			GetWorldTimerManager().SetTimer(ArriveSoundTimer, this, &ATeleportCharacter::PlayArriveSoundAtPendingLocation, TriggerDelay, false);
		}
		else
		{
			PlayArriveSoundAtPendingLocation();
		}
	}

	Traveler->StartTravel(Sections, TravelSpeed);
}

void ATeleportCharacter::FinishBeamTravel()
{
	if (!bTeleportPending)
	{
		return;
	}

	// 4) 구체에서 파티클이 나오며 AppearDuration 동안 줄어들어 사라짐
	ABeamTraveler* Traveler = ActiveTraveler.Get();
	const FVector ArrivalLocation = IsValid(Traveler) ? Traveler->GetActorLocation() : PendingDestination;
	if (AppearFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), AppearFX, ArrivalLocation, GetActorRotation());
	}
	if (ArriveSound && !bArriveSoundScheduled)
	{
		bArriveSoundScheduled = true;
		PendingArriveSoundLocation = ArrivalLocation;
		if (ArriveSoundDelay > KINDA_SMALL_NUMBER)
		{
			GetWorldTimerManager().SetTimer(ArriveSoundTimer, this, &ATeleportCharacter::PlayArriveSoundAtPendingLocation, ArriveSoundDelay, false);
		}
		else
		{
			PlayArriveSoundAtPendingLocation();
		}
	}
	if (IsValid(Traveler))
	{
		Traveler->Disappear(AppearDuration);
	}

	// 5) 구체가 다 사라지는 시점에 캐릭터 나타남
	if (AppearDuration > KINDA_SMALL_NUMBER)
	{
		GetWorldTimerManager().SetTimer(TravelPhaseTimer, this, &ATeleportCharacter::ExecuteTeleport, AppearDuration, false);
	}
	else
	{
		ExecuteTeleport();
	}
}

void ATeleportCharacter::PlayArriveSoundAtPendingLocation()
{
	if (ArriveSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ArriveSound, PendingArriveSoundLocation, 1.f, 1.f, ArriveSoundStartTime);
	}
}

FVector ATeleportCharacter::FindSafeLandingSpot(const FVector& Desired, const FVector& Fallback) const
{
	UWorld* World = GetWorld();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!World || !Capsule)
	{
		return Desired;
	}

	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());

	// 캐릭터 캡슐 기준 콜리전으로 검사 (걷기를 막는 것들 = 끼일 수 있는 것들)
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SafeLanding), false, this);
	FCollisionResponseParams ResponseParams;
	Capsule->InitSweepCollisionParams(Params, ResponseParams);
	const ECollisionChannel PawnChannel = Capsule->GetCollisionObjectType();

	auto IsFree = [&](const FVector& Pos) -> bool
	{
		return !World->OverlapBlockingTestByChannel(Pos, FQuat::Identity, PawnChannel, Shape, Params, ResponseParams);
	};
	// 벽 너머로 빠져나가지 않도록, 도착 지점에서 후보 지점까지 막힘이 없어야 함
	auto IsReachable = [&](const FVector& Pos) -> bool
	{
		return !World->LineTraceTestByChannel(Desired, Pos, PawnChannel, Params, ResponseParams);
	};

	if (IsFree(Desired))
	{
		return Desired;
	}

	const float Step = FMath::Max(LandingSearchStep, 1.f);
	const float Radius = FMath::Max(LandingSearchRadius, Step);

	// 1) 위쪽: 바닥·계단·풀에 발이 파묻힌 경우가 가장 흔함
	for (float Distance = Step; Distance <= Radius; Distance += Step)
	{
		const FVector Candidate = Desired + FVector::UpVector * Distance;
		if (IsFree(Candidate) && IsReachable(Candidate))
		{
			return Candidate;
		}
	}

	// 2) 주변 수평 8방향, 가까운 거리부터
	for (float Distance = Step; Distance <= Radius; Distance += Step)
	{
		for (int32 i = 0; i < 8; ++i)
		{
			const FVector Candidate = Desired + FRotator(0.f, i * 45.f, 0.f).Vector() * Distance;
			if (IsFree(Candidate) && IsReachable(Candidate))
			{
				return Candidate;
			}
		}
	}

	// 3) 엔진 기본 보정
	FVector EngineSpot = Desired;
	if (World->FindTeleportSpot(this, EngineSpot, GetActorRotation()) && IsFree(EngineSpot))
	{
		return EngineSpot;
	}

	// 4) 그래도 없으면 출발한 자리로 (캐릭터가 벽 속에 갇히는 것보다 나음)
	return IsFree(Fallback) ? Fallback : Desired;
}

void ATeleportCharacter::SetMeshShrinkAlpha(float Alpha)
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp || !bMeshScaleSaved)
	{
		return;
	}

	// 처음엔 천천히, 끝으로 갈수록 빠르게 줄어듦
	const float Scale = FMath::Lerp(1.f, FMath::Clamp(VanishEndScale, 0.f, 1.f), FMath::InterpEaseIn(0.f, 1.f, Alpha, 2.f));
	const float SafeScale = FMath::Max(Scale, 0.001f);

	MeshComp->SetRelativeScale3D(MeshBaseScale * SafeScale);
	// 메시 원점(발)이 캡슐 중심 아래에 있으므로, 위치도 같은 비율로 당겨서 몸 중심을 향해 줄어들게 함
	MeshComp->SetRelativeLocation(MeshBaseLocation * SafeScale);
}

void ATeleportCharacter::RestoreMeshScale()
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp || !bMeshScaleSaved)
	{
		return;
	}
	MeshComp->SetRelativeScale3D(MeshBaseScale);
	MeshComp->SetRelativeLocation(MeshBaseLocation);
	bMeshScaleSaved = false;
}

void ATeleportCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(TravelPhaseTimer);
	GetWorldTimerManager().ClearTimer(ArriveSoundTimer);
	bArriveSoundScheduled = false;
	if (ABeamTraveler* Traveler = ActiveTraveler.Get())
	{
		Traveler->OnFinished.Unbind();
		Traveler->Destroy();
	}
	ActiveTraveler = nullptr;

	Super::EndPlay(EndPlayReason);
}

void ATeleportCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	bCanFire = true;

	// 8. 높은 곳에서 떨어졌을 때 소리
	if (bTrackingFall)
	{
		bTrackingFall = false;
		const float FallHeight = FallPeakZ - GetActorLocation().Z;
		if (HardLandSound && FallHeight >= LandSoundMinFallHeight)
		{
			UGameplayStatics::PlaySoundAtLocation(this, HardLandSound, GetActorLocation());
		}
	}
}

void ATeleportCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	// 공중 상태가 시작되면 그 높이부터 낙하 높이 측정
	if (GetCharacterMovement() && GetCharacterMovement()->MovementMode == MOVE_Falling && PrevMovementMode != MOVE_Falling)
	{
		bTrackingFall = true;
		FallPeakZ = GetActorLocation().Z;
	}
}
void ATeleportCharacter::UpdateCameraByPitch()
{
	if (!Controller || !CameraBoom)
	{
		return;
	}

	const float CurrentPitch = FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch);

	// 10도 ~ 55도 구간 정규화 (0 ~ 1)
	const float RawAlpha = FMath::GetMappedRangeValueClamped(
		FVector2D(FirstPersonBlendStartPitch, FirstPersonBlendEndPitch),
		FVector2D(0.f, 1.f),
		CurrentPitch
	);

	// 1인칭 진입 시 카메라 랙과 스프링암 충돌 즉시 해제
	const bool bIsThirdPerson = (RawAlpha <= KINDA_SMALL_NUMBER);
	CameraBoom->bEnableCameraLag = bIsThirdPerson;
	CameraBoom->bDoCollisionTest = bIsThirdPerson;

	// 팔 길이(뒤)와 Y(옆)는 초반에 빠르게 0으로 당겨서 아래로 처지는 현상 방지
	const float PullInAlpha = FMath::InterpEaseOut(0.f, 1.f, RawAlpha, 3.0f);
	// 눈높이(Z)는 부드럽게 상승
	const float HeightAlpha = FMath::SmoothStep(0.f, 1.f, RawAlpha);

	CameraBoom->TargetArmLength = FMath::Lerp(DefaultArmLength, 0.f, PullInAlpha);
	CameraBoom->TargetOffset = FMath::Lerp(DefaultTargetOffset, FirstPersonTargetOffset, HeightAlpha);

	// SocketOffset은 1인칭 완료 시 (0, 0, 0)이 되도록 보간 (제자리 회전)
	CameraBoom->SocketOffset = FVector(
		FMath::Lerp(DefaultSocketOffset.X, 0.f, PullInAlpha),
		FMath::Lerp(DefaultSocketOffset.Y, 0.f, PullInAlpha),
		FMath::Lerp(DefaultSocketOffset.Z, 0.f, HeightAlpha)
	);

	if (USkeletalMeshComponent* CharMesh = GetMesh())
	{
		// PullInAlpha 기준으로 카메라가 몸에 가까워지면 즉시 메시 숨김
		const bool bShouldHideMesh = (PullInAlpha >= HideMeshAlphaThreshold);
		if (CharMesh->bOwnerNoSee != bShouldHideMesh)
		{
			CharMesh->SetOwnerNoSee(bShouldHideMesh);
		}
	}

}
void ATeleportCharacter::RespawnToStart()
{
	// 진행 중이던 빛 이동/타이머/차지 상태 모두 취소
	GetWorldTimerManager().ClearTimer(TeleportTimer);
	GetWorldTimerManager().ClearTimer(TravelPhaseTimer);
	GetWorldTimerManager().ClearTimer(ArriveSoundTimer);
	bArriveSoundScheduled = false;

	if (ABeamTraveler* Traveler = ActiveTraveler.Get())
	{
		Traveler->OnFinished.Unbind();
		Traveler->Destroy();
	}
	ActiveTraveler = nullptr;

	bCharging = false;
	bTeleportPending = false;
	bShrinking = false;
	HoldTime = 0.f;
	bCanFire = true;

	RestoreMeshScale();
	SetActorEnableCollision(true);
	SetActorHiddenInGame(false);

	// 추락 가속도 초기화 후 시작 지점으로 순간이동
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->SetMovementMode(MOVE_Walking);
	}

	SetActorTransform(StartTransform, false, nullptr, ETeleportType::TeleportPhysics);

	// 카메라 시점도 시작 방향 및 캐릭터로 복구
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetControlRotation(StartTransform.Rotator());
		if (PC->GetViewTarget() != this)
		{
			PC->SetViewTarget(this);
		}
	}
}