// BeamTraveler.h
// 빛 발사 연출용 "빛 폰".
// 캐릭터가 미리 계산한 빛 경로(구간 목록)를 따라 일정 속도로 날아가고, 끝에 도착하면 캐릭터에게 알림.
// 사라지는 연출(Disappear)은 캐릭터가 타이밍에 맞춰 호출.
// - 판정(거울/유리/포탈/끼임 보정)은 캐릭터의 ComputeBeamPath 결과를 그대로 따라가기만 하므로 기존과 동일
// - 포탈 구간 사이는 날아가지 않고 출구로 바로 넘어감
// - 카메라가 따라올 수 있도록 스프링암 + 카메라를 가짐 (회전은 플레이어 컨트롤러 회전을 따라감)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BeamTraveler.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class USpringArmComponent;
class UCameraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMesh;
class AController;
class USoundBase;
class UAudioComponent;

DECLARE_DELEGATE(FOnBeamTravelFinished);

UCLASS(Blueprintable)
class UPLIGHTNOW_API ABeamTraveler : public AActor
{
	GENERATED_BODY()

public:
	ABeamTraveler();

	virtual void Tick(float DeltaTime) override;

	/**
	 * 이동 시작.
	 * InSections: 캐릭터 ComputeBeamPath 결과 (포탈을 지날 때마다 새 구간)
	 * InSpeed: 이동 속도 (cm/s)
	 */
	void StartTravel(const TArray<TArray<FVector>>& InSections, float InSpeed);

	/**
	 * 사라지는 연출 시작. Duration 동안 구체와 빛이 줄어들다가 사라지고, 그 뒤 LingerTime 후 액터 삭제.
	 * Duration이 0이면 바로 사라짐
	 */
	void Disappear(float Duration);

	/** 경로 끝에 도착했을 때 (또는 도중에 파괴됐을 때) 한 번 호출 */
	FOnBeamTravelFinished OnFinished;

	/** 카메라 회전을 따라갈 컨트롤러. 없으면 생성 시 회전 고정 */
	TWeakObjectPtr<AController> FollowController;

	// ---------- 연출 설정 (캐릭터에서 덮어쓸 수 있음) ----------
	/** 빛 폰에 붙어서 따라다니는 파티클 (노란 빛 꼬리 등) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|FX")
	TObjectPtr<UNiagaraSystem> TrailSystem;

	/** 도착해서 사라질 때 그 자리에 한 번 터지는 파티클 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|FX")
	TObjectPtr<UNiagaraSystem> FinishSystem;

	/** 포탈을 지날 때 입구/출구에 터지는 파티클 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|FX")
	TObjectPtr<UNiagaraSystem> PortalJumpSystem;

	// ---------- 사운드 (비워 두면 소리 없음) ----------
	/** 2. 빛이 날아가는 동안 빛 폰에 붙어서 반복 재생 (사운드 에셋에서 루프를 켜 둘 것). 도착하면 페이드 아웃 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Sound")
	TObjectPtr<USoundBase> TravelLoopSound;

	/** 3. 포탈을 지나는 순간 (출구 위치) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Sound")
	TObjectPtr<USoundBase> PortalSound;

	/** 4. 거울에 반사되는 순간 (반사 지점) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Sound")
	TObjectPtr<USoundBase> ReflectSound;

	/** 구체 색 (기본 노랑). 구체 머티리얼의 OrbColorParamName 벡터 파라미터로 들어감 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Look")
	FLinearColor OrbColor = FLinearColor(1.f, 0.82f, 0.15f);

	/** 이동 중 구체 메시를 보여줄지. 끄면 구체는 투명(안 보임)하고 빛과 파티클만 보임 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Look")
	bool bShowOrb = false;

	// ---------- 가운데 빛줄기 기둥 ----------
	/** 출발점부터 현재 빛 위치까지 끊김 없는 빛 기둥을 그릴지 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Beam")
	bool bShowBeam = true;

	/** 빛 기둥 지름 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Beam", meta = (ClampMin = "0.1"))
	float BeamDiameter = 20.f;

	/** 빛 기둥 색. 머티리얼의 "Color" 벡터 파라미터로 들어감 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Beam")
	FLinearColor BeamColor = FLinearColor(1.f, 0.75f, 0.2f);

	/** 빛 기둥 밝기. 머티리얼의 "Intensity" 스칼라 파라미터로 들어감 (클수록 블룸이 강해짐) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Beam", meta = (ClampMin = "0"))
	float BeamIntensity = 15.f;

	/** 빛 기둥 머티리얼 (발광 머티리얼). 비어 있거나 못 찾으면 구체 머티리얼 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BeamTraveler|Beam")
	TSoftObjectPtr<UMaterialInterface> BeamMaterial;

protected:
	virtual void BeginPlay() override;
	virtual void Destroyed() override;

	// ---------- 블루프린트 연출용 이벤트 ----------
	UFUNCTION(BlueprintImplementableEvent, Category = "BeamTraveler|Events")
	void OnTravelStarted();

	UFUNCTION(BlueprintImplementableEvent, Category = "BeamTraveler|Events")
	void OnPortalJump(FVector EntryLocation, FVector ExitLocation);

	UFUNCTION(BlueprintImplementableEvent, Category = "BeamTraveler|Events")
	void OnTravelFinished(FVector FinalLocation);

	// ---------- 컴포넌트 ----------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BeamTraveler")
	TObjectPtr<USceneComponent> SceneRoot;

	/** 노란 빛 구체 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BeamTraveler")
	TObjectPtr<UStaticMeshComponent> Orb;

	/** 구체 주변을 비추는 노란 빛 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BeamTraveler")
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BeamTraveler")
	TObjectPtr<UNiagaraComponent> Trail;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BeamTraveler")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BeamTraveler")
	TObjectPtr<UCameraComponent> FollowCamera;

	// ---------- 설정 ----------
	/** 구체 머티리얼. 비우면 엔진 기본 도형 머티리얼 사용. 발광 머티리얼로 바꾸면 더 빛나 보임 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "BeamTraveler|Look")
	TObjectPtr<UMaterialInterface> OrbMaterial;

	/** 구체 색을 넣을 머티리얼 벡터 파라미터 이름 (엔진 기본 도형 머티리얼은 "Color") */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "BeamTraveler|Look")
	FName OrbColorParamName = TEXT("Color");

	/** 도착 후 액터를 지우기까지 기다리는 시간 (초). 꼬리 파티클이 사라지고 카메라가 돌아갈 시간 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "BeamTraveler", meta = (ClampMin = "0"))
	float LingerTime = 0.6f;

	/** 나타날 때 구체가 0에서 원래 크기로 커지는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "BeamTraveler|Look", meta = (ClampMin = "0"))
	float GrowTime = 0.15f;

private:
	void Finish();
	void Vanish();
	void SetOrbAlpha(float Alpha);
	void SpawnOneShot(UNiagaraSystem* System, const FVector& Location) const;

	// 빛 기둥: 지나온 직선마다 원기둥 하나, 꺾이는 곳마다 구체 하나를 붙여 하나로 이어 보이게 함
	UStaticMeshComponent* AddBeamPiece(UStaticMesh* Mesh);
	void PlaceSegment(UStaticMeshComponent* Piece, const FVector& A, const FVector& B) const;
	void BeginBeamSegment(const FVector& Start, bool bAddJoint);
	void EndBeamSegment(const FVector& End);
	void ApplyBeamThickness();
	void HideBeam();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BeamSegments;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BeamJoints;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> CurrentSegment;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BeamMID;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CylinderMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> SphereMeshAsset;

	FVector CurrentSegmentStart = FVector::ZeroVector;
	float BeamAlpha = 1.f;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> TravelAudio;

	void StopTravelSound();

	TArray<TArray<FVector>> Sections;
	int32 SectionIndex = 0;
	int32 PointIndex = 0;
	float Speed = 3000.f;
	bool bTraveling = false;

	// 크기 연출 (나타날 때 커짐 / 사라질 때 작아짐)
	FVector OrbBaseScale = FVector(0.3f);
	float GlowBaseIntensity = 8000.f;
	float GrowElapsed = 0.f;
	bool bGrowing = false;
	float DisappearElapsed = 0.f;
	float DisappearDuration = 0.f;
	bool bDisappearing = false;
	bool bVanished = false;
};
