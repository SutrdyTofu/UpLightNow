// TeleportCharacter.h
// 마우스 홀드 시간에 비례한 길이의 빛줄기를 쏘고, 빛줄기가 끝나는 곳으로 순간이동하는 캐릭터.
// - 일반 오브젝트(벽)에 닿으면 그 지점에서 종료
// - 거울(IBeamMirror 구현 또는 "Mirror" 태그)에 닿으면 반사 후 한 번 더 진행
// - 유리("Glass" 태그)는 빛줄기가 투과하고, 플레이어도 빛줄기를 따라 유리 건너편으로 순간이동
// - 포탈(ABeamPortal)에 닿으면 짝 포탈로 이동한 뒤 가던 방향 그대로 계속 진행
// - 이동 연출(bUseBeamTravel): 캐릭터가 사라지고 빛 폰(ABeamTraveler)이 경로를 따라 날아간 뒤, 도착 지점에 캐릭터가 나타남

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "TeleportCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputMappingContext;
class UInputAction;
class UCurveFloat;
class UNiagaraSystem;
class ABeamTraveler;
class USoundBase;

UCLASS()
class UPLIGHTNOW_API ATeleportCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ATeleportCharacter();

	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UFUNCTION(BlueprintPure, Category = "Teleport")
	bool IsCharging() const { return bCharging; }

	/** 0~1. 현재 홀드 진행도 (곡선 적용 전) */
	UFUNCTION(BlueprintPure, Category = "Teleport")
	float GetChargeAlpha() const;

	UFUNCTION(BlueprintCallable, Category = "Teleport")
	void RespawnToStart();

protected:
	virtual void BeginPlay() override;
	virtual void NotifyControllerChanged() override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;

	// ---------- 사운드 (비워 두면 소리 없음) ----------
	/** 1. 빛 발사 순간 (캐릭터 위치) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound")
	TObjectPtr<USoundBase> FireSound;

	/** 5. 도착 사운드 (빛 이동 모드에서는 빛 폰 도착 순간 재생, ArriveSoundDelay로 지연 조절 가능) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound")
	TObjectPtr<USoundBase> ArriveSound;

	/** 빛 폰 도착 시점 기준 ArriveSound 재생 오프셋 (초). 0이면 도착 즉시, 음수(-0.15 등)면 도착 전에 미리 재생, 양수면 늦게 재생 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound")
	float ArriveSoundDelay = 0.f;

	/** ArriveSound 음원 자체의 시작 지점 건너뛰기 (초). 오디오 앞부분 무음/페이드인을 잘라내고 바로 재생하고 싶을 때 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound", meta = (ClampMin = "0"))
	float ArriveSoundStartTime = 0.f;

	/** 2-1. 사람 발소리: 땅 위를 걸을 때 FootstepInterval(cm)마다 발밑에서 재생 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound")
	TObjectPtr<USoundBase> FootstepSound;

	/** 발소리 간격 (걸은 거리, cm). 보폭에 맞춰 조절 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound", meta = (ClampMin = "10"))
	float FootstepInterval = 140.f;

	/** 이 속도(cm/s)보다 느리면 발소리 없음 (제자리에서 살짝 움직일 때 방지) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound", meta = (ClampMin = "0"))
	float FootstepMinSpeed = 60.f;

	/** 2-2. 낙하 중 쇠고랑 소리: 공중에서 FallingChainMinSpeed 이상 속도로 낙하할 때만 발목에서 반복 재생 (지면 걷기와 겹치지 않음) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound")
	TObjectPtr<USoundBase> FallingChainSound;

	/** 낙하 중 쇠고랑 소리가 울리기 시작하는 최소 하강 속도 (cm/s). Monk2BlendSpace 최대 속도 축(600) 기준 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound", meta = (ClampMin = "0"))
	float FallingChainMinSpeed = 600.f;

	/** 낙하 중 쇠고랑 소리 반복 간격 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound", meta = (ClampMin = "0.05"))
	float FallingChainInterval = 0.45f;

	/** 8. LandSoundMinFallHeight 이상 높이에서 떨어져 착지했을 때 (착지 위치) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound")
	TObjectPtr<USoundBase> HardLandSound;

	/** 이 높이(cm) 이상 떨어져야 HardLandSound 재생 (공중에서 가장 높았던 지점 기준) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Sound", meta = (ClampMin = "0"))
	float LandSoundMinFallHeight = 500.f;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---------- 블루프린트 연출용 이벤트 (사운드, UI, 카메라 효과 등) ----------
	UFUNCTION(BlueprintImplementableEvent, Category = "Teleport|Events")
	void OnChargeStarted();

	/** 홀드 중 매 프레임 호출. Alpha: 0~1 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Teleport|Events")
	void OnChargeUpdated(float Alpha);

	UFUNCTION(BlueprintImplementableEvent, Category = "Teleport|Events")
	void OnBeamFired(float BeamLength, FVector Destination);

	UFUNCTION(BlueprintImplementableEvent, Category = "Teleport|Events")
	void OnTeleported();

	/** 빛 이동 연출 1단계 시작 (캐릭터에서 파티클이 나오기 시작할 때) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Teleport|Events")
	void OnVanishStarted();

	/** 빛 이동 연출에서 캐릭터가 사라지고 빛 폰으로 바뀐 직후 호출 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Teleport|Events")
	void OnVanished();

	// ---------- 입력 ----------
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void StartCharge();
	void ReleaseCharge();

	// ---------- 빔 / 순간이동 ----------
	float GetBeamLengthFromHold() const;
	FVector GetAimDirection() const;
	bool IsMirror(const AActor* Actor) const;
	bool IsGlass(const AActor* Actor) const;

	/**
	 * 빔 경로 계산.
	 * OutSections: 끊기지 않고 이어지는 빛줄기 구간 목록 (연출용). 포탈을 지날 때마다 새 구간이 시작됨
	 *              OutSections[0][0]=시작, 마지막 구간의 마지막 점=빛줄기 끝
	 * OutDestination: 순간이동 목적지 (= 빛줄기 끝. 유리는 무시하고 통과)
	 * 반환값: 이동 가능한 목적지가 있으면 true
	 */
	bool ComputeBeamPath(float TotalLength, TArray<TArray<FVector>>& OutSections, FVector& OutDestination) const;

	/**
	 * 유리를 지난 뒤의 도착 지점 보정. 도착한 캐릭터 캡슐이 유리 등과 겹치면
	 * 1) 빛줄기 진행 방향(유리 건너편)으로 조금씩 밀어서 빈 자리를 찾고
	 * 2) 앞이 막혀 있으면 반대 방향(유리 앞쪽)으로 찾음
	 * BeamParams: 빔 스윕에 쓰던 쿼리 파라미터 (통과한 유리가 무시 목록에 들어 있어야 함)
	 */
	FVector ResolveLandingOverlap(const FVector& Destination, const FVector& Dir, const FCollisionQueryParams& BeamParams) const;

	void FireBeam(float BeamLength);
	/** 구간마다 빛줄기 연출을 따로 생성 (포탈 입구와 출구 사이를 선으로 잇지 않기 위함) */
	void SpawnBeamFX(const TArray<TArray<FVector>>& Sections) const;
	void ExecuteTeleport();

	// ---------- 빛 이동 연출 (사라짐 → 빛 폰 이동 → 나타남) ----------
	/** 1) 캐릭터에서 파티클이 나오기 시작 → VanishDuration 후 BeginTravelAfterVanish */
	void StartBeamTravel(const TArray<TArray<FVector>>& Sections);
	/** 2~3) 캐릭터를 숨기고 빛 폰 생성, 경로 이동 시작 */
	void BeginTravelAfterVanish();
	/** 4) 빛 폰 도착: 구체에서 파티클이 나오며 줄어듦 → AppearDuration 후 ExecuteTeleport(5단계) */
	void FinishBeamTravel();

	/**
	 * 끼임 방지: 도착 지점에 캐릭터 캡슐이 들어갈 빈 자리가 있는지 확인하고, 없으면
	 * 1) 위쪽으로 2) 주변으로 조금씩 옮겨 빈 자리를 찾고 3) 엔진 FindTeleportSpot 4) 그래도 없으면 Fallback 위치
	 */
	FVector FindSafeLandingSpot(const FVector& Desired, const FVector& Fallback) const;

protected:
	// ---------- 컴포넌트 ----------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	// ---------- 입력 에셋 ----------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	/** Axis2D: W/S -> Y축, A/D -> X축 (매핑 모디파이어는 안내 참고) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	/** Axis2D: 마우스 XY */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	/** Digital(bool): 마우스 좌클릭 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> ChargeAction;

	// ---------- 충전 / 길이 ----------
	/** 짧게 탭했을 때의 최소 길이 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Charge", meta = (ClampMin = "0"))
	float MinBeamLength = 300.f;

	/** 최대 길이 (cm). 이 이상은 충전해도 늘어나지 않음 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Charge", meta = (ClampMin = "0"))
	float MaxBeamLength = 1500.f;

	/** 최대 길이에 도달하는 데 필요한 홀드 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Charge", meta = (ClampMin = "0.05"))
	float MaxHoldTime = 2.0f;

	/** X: 홀드 진행도(0~1), Y: 길이 비율(0~1). 비워두면 선형. 난이도 튜닝의 핵심 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Charge")
	TObjectPtr<UCurveFloat> ChargeCurve;

	// ---------- 빔 규칙 ----------
	/** 빔 충돌 채널. 프로젝트 설정에서 "Beam" 트레이스 채널을 만들면 보통 GameTraceChannel1 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam")
	TEnumAsByte<ECollisionChannel> BeamTraceChannel = ECC_GameTraceChannel1;

	/** 거울에서 반사 가능한 횟수 (요구사항: 1) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam", meta = (ClampMin = "0", ClampMax = "4"))
	int32 MaxReflections = 1;

	/** true: 남은 길이를 이어서 사용 / false: ReflectedBeamLength 고정 길이 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam")
	bool bUseRemainingLengthAfterReflection = true;

	/** 위 옵션이 false일 때 반사 후 진행할 길이 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam", meta = (ClampMin = "0"))
	float ReflectedBeamLength = 1000.f;

	/**
	 * 거울 충전 모드. 켜면 거울에 반사될 때마다 처음 충전한 길이만큼 다시 진행하고, 반사 횟수 제한(MaxReflections)이 없어짐.
	 * 끄면 기존 규칙(MaxReflections / Use Remaining Length After Reflection)을 그대로 사용
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Beam")
	bool bRefillLengthOnReflection = false;

	/** 거울 충전 모드에서 무한 반사(마주 보는 거울 등)를 막기 위한 안전 상한. 이 횟수를 넘으면 그 자리에서 멈춤 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Beam", meta = (ClampMin = "1", ClampMax = "200", EditCondition = "bRefillLengthOnReflection"))
	int32 RefillModeSafetyMaxReflections = 30;

	/** 반사 강화(Reflect Boost 오브젝트 상호작용) 중 허용하는 최대 반사 횟수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Beam", meta = (ClampMin = "1", ClampMax = "500"))
	int32 BoostMaxReflections = 50;

	/** 반사 강화 중 최대 충전 길이 (cm). 강화된 발사는 충전에 따라 MinBeamLength~이 값까지 나가고, 반사할 때마다 이 길이만큼 다시 진행 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Beam", meta = (ClampMin = "0"))
	float BoostBeamLength = 3500.f;

	/** 반사 강화된 발사의 빛 이동 속도 (cm/s). 평소 속도는 BeamTravelSpeed */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Beam", meta = (ClampMin = "1"))
	float BoostTravelSpeed = 2500.f;

	/** 반사 강화가 남아 있는지 (다음 빛 발사 한 번에 적용 후 꺼짐) */
	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category = "Teleport|Beam")
	bool bReflectBoostPending = false;

public:
	/** 반사 강화 부여: 다음 빛 발사 한 번은 BoostMaxReflections번까지 반사, 반사마다 최대 충전 길이만큼 다시 진행 */
	UFUNCTION(BlueprintCallable, Category = "Teleport|Beam")
	void GrantReflectBoost() { bReflectBoostPending = true; }

	UFUNCTION(BlueprintPure, Category = "Teleport|Beam")
	bool HasReflectBoost() const { return bReflectBoostPending; }

	/**
	 * 긴급 탈출: 마지막으로 빛줄기가 통과한 포탈(출구) 앞으로 바로 이동.
	 * 끼거나 엉뚱한 곳으로 튕겨 나갔을 때 쓰는 실제 게임용 기능 (EmergencyEscapeKey, 기본 P)
	 * 아직 포탈을 한 번도 지나지 않았거나, 빛 이동 중이거나, 쿨타임 중이면 false
	 */
	UFUNCTION(BlueprintCallable, Category = "Teleport|Escape")
	bool EmergencyEscape();

	/** 긴급 탈출로 돌아갈 포탈이 있는지 */
	UFUNCTION(BlueprintPure, Category = "Teleport|Escape")
	bool HasEscapePoint() const { return LastEscapePortal.IsValid(); }

protected:
	// ---------- 긴급 탈출 ----------
	/** 긴급 탈출 키 (기본 P). None으로 두면 키로는 동작하지 않음 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Escape")
	FKey EmergencyEscapeKey = EKeys::P;

	/** 포탈 면에서 이만큼(cm) 앞에 도착. 빛이 포탈을 빠져나간 쪽 면으로 나옴 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Escape", meta = (ClampMin = "0"))
	float EscapeArrivalOffset = 150.f;

	/** 연타 방지 쿨타임 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Escape", meta = (ClampMin = "0"))
	float EscapeCooldown = 1.f;

	/** 블루프린트 연출용: 긴급 탈출 직후 (도착 위치) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Teleport|Escape")
	void OnEmergencyEscape(FVector ArrivalLocation);


	/** 거울로 인식할 액터 태그 (IBeamMirror 인터페이스 대신 사용 가능) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam")
	FName MirrorTag = TEXT("Mirror");

	/** 유리로 인식할 액터 태그. 빛줄기와 순간이동은 투과, 걸어서는 통과 불가 (걷기 차단은 유리 메시의 Pawn 콜리전을 Block으로) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam")
	FName GlassTag = TEXT("Glass");

	/** 빛줄기 한 번에 투과할 수 있는 유리의 최대 개수 (무한 루프 방지) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam", meta = (ClampMin = "0", ClampMax = "16"))
	int32 MaxGlassPassCount = 8;

	/**
	 * 빛줄기 충돌 판정 구체 반지름 (cm). 기본 15 = 예전 빛 구체(지름 30cm)와 같은 굵기.
	 * 빛은 이 굵기로 부딪히고, 도착할 때 캐릭터가 들어갈 자리는 끼임 방지로 따로 찾음.
	 * 0 이하로 두면 예전처럼 캐릭터 캡슐 크기로 판정 (캐릭터가 지나갈 수 있는 길로만 빛이 감)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Teleport|Beam", meta = (ClampMin = "0"))
	float BeamTraceRadius = 15.f;

	/** 유리를 지나 도착했을 때 캡슐이 겹치면 빈 자리를 찾아 밀어낼 최대 거리 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam", meta = (ClampMin = "0"))
	float GlassLandingSearchDistance = 200.f;

	/** 위 보정에서 한 번에 밀어 보는 간격 (cm). 작을수록 정확하지만 검사 횟수가 늘어남 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam", meta = (ClampMin = "1"))
	float GlassLandingSearchStep = 10.f;

	/** 빛줄기 한 번에 통과할 수 있는 포탈의 최대 횟수 (포탈끼리 마주 보는 경우의 무한 루프 방지, 반사 횟수와 별개) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam", meta = (ClampMin = "0", ClampMax = "16"))
	int32 MaxPortalPassCount = 4;

	/** 반사 후 재충돌 방지를 위해 법선 방향으로 띄우는 거리 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam")
	float ReflectionStartOffset = 2.f;

	/** true: 카메라 중앙 조준점으로 빔 방향 보정 (오버더숄더 시차 보정). false: 컨트롤 회전 방향 그대로 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Beam")
	bool bUseCameraAimCorrection = false;

	// ---------- 연출 ----------
	/** 발사 후 실제 이동까지의 지연 (초). 0이면 즉시 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|FX", meta = (ClampMin = "0"))
	float TeleportDelay = 0.1f;

	/** true: 사라짐 → 빛 폰이 경로를 따라 이동 → 도착 지점에 나타남 / false: 기존처럼 빛줄기 표시 후 바로 순간이동 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel")
	bool bUseBeamTravel = true;

	/** 빛 폰 클래스. 비우면 기본 노란 구체(ABeamTraveler) 사용. 블루프린트로 상속해서 모양을 바꿀 수 있음 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel")
	TSubclassOf<ABeamTraveler> BeamTravelerClass;

	/** 빛 폰 이동 속도 (cm/s). 500이면 최대 거리 1500을 3초에 이동 (짧게 쏘면 그만큼 빨리 도착) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel", meta = (ClampMin = "10"))
	float BeamTravelSpeed = 2000.f;

	/** 1단계: 캐릭터에서 파티클이 나오기 시작해 빛 폰(구체)으로 바뀔 때까지 걸리는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel", meta = (ClampMin = "0"))
	float VanishDuration = 0.15f;

	/** 4~5단계: 도착한 구체에서 파티클이 나오기 시작해 캐릭터로 바뀔 때까지 걸리는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel", meta = (ClampMin = "0"))
	float AppearDuration = 0.4f;

	/** 1단계 동안 캐릭터 메시가 줄어드는 마지막 크기 비율 (1 = 원래 크기, 0 = 점). 파티클과 동시에 VanishDuration 동안 줄어듦 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel", meta = (ClampMin = "0", ClampMax = "1"))
	float VanishEndScale = 0.05f;

	/** 카메라가 캐릭터 ↔ 빛 폰 사이를 옮겨 갈 때 섞는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel", meta = (ClampMin = "0"))
	float CameraBlendTime = 0.15f;

	/** 1단계: 캐릭터가 사라지기 시작할 때 그 자리에서 나오는 파티클 (노란 빛, VanishDuration 동안 보이도록) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel")
	TObjectPtr<UNiagaraSystem> VanishFX;

	/** 2~3단계: 빛 폰에 붙어 따라다니는 파티클. 비우면 빛 폰 클래스의 설정 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel")
	TObjectPtr<UNiagaraSystem> TravelTrailFX;

	/** 4단계 끝: 구체가 완전히 사라지는 순간 터지는 파티클. 비우면 빛 폰 클래스의 설정 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel")
	TObjectPtr<UNiagaraSystem> TravelEndFX;

	/** 4~5단계: 빛 폰이 도착하는 순간 구체 자리에서 나오는 파티클 (AppearDuration 동안 보이도록). 일반 모드에서는 도착 시 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel")
	TObjectPtr<UNiagaraSystem> AppearFX;

	/** 끼임 방지: 도착 지점이 막혀 있을 때 빈 자리를 찾아볼 최대 거리 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel", meta = (ClampMin = "0"))
	float LandingSearchRadius = 150.f;

	/** 끼임 방지: 빈 자리를 찾을 때 한 번에 옮겨 보는 간격 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|Travel", meta = (ClampMin = "1"))
	float LandingSearchStep = 10.f;

	/** 빔 나이아가라 시스템. User 파라미터에 Position Array(BeamPointsParamName)가 있어야 함 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|FX")
	TObjectPtr<UNiagaraSystem> BeamFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|FX")
	FName BeamPointsParamName = TEXT("BeamPoints");

	/** 나이아가라가 없을 때 대체로 디버그 라인을 그림 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Teleport|FX")
	bool bDrawDebugBeam = false;

	// ---------- 카메라 ----------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float CameraPitchMin = -70.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float CameraPitchMax = 70.f;

	/** 오버더숄더 -> 1인칭 전환이 시작되는 Pitch 각도 (도) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float FirstPersonBlendStartPitch = 10.f;

	/** 완전한 1인칭이 되는 Pitch 각도 (도) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float FirstPersonBlendEndPitch = 45.f;

	/** 1인칭 전환 시 회전하지 않고 고정될 눈높이 오프셋 (TargetOffset에 적용, Z가 눈높이) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	FVector FirstPersonTargetOffset = FVector(0.f, 0.f, 80.f);

	/** 1인칭 전환 시 시선 방향으로 살짝 빼줄 오프셋 (SocketOffset에 적용, Z는 0 유지) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	FVector FirstPersonSocketOffset = FVector(10.f, 0.f, 0.f);

	/** 이 비율(0~1) 이상으로 1인칭에 가까워지면 본인 캐릭터 메시를 숨겨 시야 가림 방지 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HideMeshAlphaThreshold = 0.75f;

private:
	bool bCanFire = true;
	bool bCharging = false;
	bool bTeleportPending = false;
	float HoldTime = 0.f;
	FVector PendingDestination = FVector::ZeroVector;
	FTimerHandle TeleportTimer;
	TWeakObjectPtr<ABeamTraveler> ActiveTraveler;
	TArray<TArray<FVector>> PendingTravelSections;
	FTimerHandle TravelPhaseTimer;
	FTimerHandle ArriveSoundTimer;
	FVector PendingArriveSoundLocation = FVector::ZeroVector;
	bool bArriveSoundScheduled = false;
	void PlayArriveSoundAtPendingLocation();

	// 1단계 캐릭터 축소 연출
	void SetMeshShrinkAlpha(float Alpha);
	void RestoreMeshScale();
	bool bShrinking = false;
	bool bMeshScaleSaved = false;
	float ShrinkElapsed = 0.f;
	FVector MeshBaseScale = FVector::OneVector;
	FVector MeshBaseLocation = FVector::ZeroVector;
	FVector TravelStartLocation = FVector::ZeroVector;

	void UpdateCameraByPitch();
	float DefaultArmLength = 300.f;
	FVector DefaultTargetOffset = FVector::ZeroVector;
	FVector DefaultSocketOffset = FVector(0.f, 60.f, 60.f);

private:
	// ---------- 긴급 탈출 상태 ----------
	/** 마지막으로 빛줄기가 통과한 출구 포탈과 그때 빛이 나간 방향 (발사할 때 확정) */
	TWeakObjectPtr<const AActor> LastEscapePortal;
	FVector LastEscapeDir = FVector::ForwardVector;
	float LastEscapeTime = -1000.f;

	/** ComputeBeamPath가 계산 중에 기록하는 값 (경로 미리 계산용이라 const 함수에서 씀) */
	mutable TWeakObjectPtr<const AActor> PathExitPortal;
	mutable FVector PathExitDir = FVector::ForwardVector;

	/** 지금 진행 중인 발사가 반사 강화된 발사인지 (빛 이동 속도 선택용) */
	bool bCurrentShotBoosted = false;

	/** 낙하 소리용: 이번 공중 상태에서 가장 높았던 Z */
	float FallPeakZ = 0.f;
	bool bTrackingFall = false;
	float FootstepDistanceAcc = 0.f;
	float FallingChainTimeAcc = 0.f;

	FTransform StartTransform;
};
