// AnkleChainComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "AnkleChainComponent.generated.h"

class USkeletalMeshComponent;

/**
 * 양쪽 발목 족쇄 소켓(StartSocketName ~ EndSocketName) 사이를
 * Verlet 로프 물리 + 90도 교차 3D 사슬 고리(InstancedStaticMesh)로 실시간 연결하는 컴포넌트.
 * - 별도 스켈레톤/PhysicsAsset 불필요
 * - 순간이동(TeleportCharacter) 시 물리 폭발 없이 자동 스냅
 * - 1인칭 시점 메시 숨김(bOwnerNoSee) 및 사라짐 축소 스케일 자동 동기화
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class UPLIGHTNOW_API UAnkleChainComponent : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UAnkleChainComponent();

	/** 사슬 시작 소켓 (왼발 족쇄 안쪽 고리) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain")
	FName StartSocketName = FName("shackle_l");

	/** 사슬 끝 소켓 (오른발 족쇄 안쪽 고리) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain")
	FName EndSocketName = FName("shackle_r");

	/** 직접 지정하지 않으면 부모 SkeletalMesh 또는 Owner Character의 Mesh를 자동 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain")
	TObjectPtr<USkeletalMeshComponent> TargetMeshOverride = nullptr;

	/** 전체 사슬 길이 (cm). 걷기 최대 보폭보다 약간 여유 있게 설정 추천 (예: 38~55) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain", meta = (ClampMin = "10.0", ClampMax = "200.0"))
	float ChainLength = 42.f;

	/** 사슬 고리 개수 (ChainLength / 약 2.8cm 정도가 자연스럽게 맞물림) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain", meta = (ClampMin = "3", ClampMax = "60"))
	int32 NumLinks = 15;

	/** 사슬 고리 메시 기본 스케일 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	FVector LinkScale = FVector(1.0f, 1.0f, 1.0f);

	/** 고리 간 번갈아 회전할 Roll 각도 (90도 = 진짜 쇠사슬 맞물림) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain")
	float LinkRollAlternation = 90.f;

	/** 원본 사슬 고리 1개의 유효 길이 (SM_AnkleChainLink 기준 약 4.35cm, 맞물림 간격 약 2.8cm). 발이 ChainLength보다 더 벌어질 때 틈이 안 생기도록 보정 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain", meta = (ClampMin = "0.5", ClampMax = "50.0"))
	float LinkNominalSpacing = 2.85f;

	/** 중력 세기 배율 (1.0 = 980 cm/s^2) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain|Physics", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float GravityScale = 1.2f;

	/** 속도 감쇠 (0.85 ~ 0.96 추천: 무거운 쇠사슬 느낌, 낮을수록 출렁임 감소) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain|Physics", meta = (ClampMin = "0.5", ClampMax = "0.995"))
	float VelocityDamping = 0.90f;

	/** 거리 제약 반복 횟수 (높을수록 덜 늘어남) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain|Physics", meta = (ClampMin = "2", ClampMax = "32"))
	int32 SolverIterations = 12;

	/** 두 발목 중 낮은 쪽 소켓 기준으로 사슬이 아래로 최대 몇 cm까지 내려갈지 제한 (바닥 뚫림 방지, 발목 높이 약 12cm 기준 9.5cm 추천) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain|Physics", meta = (ClampMin = "0.0", ClampMax = "50.0"))
	float MaxDropBelowAnkles = 9.5f;

	/** 캐릭터 이동/낙하 속도를 사슬이 따라가는 비율 (0.85~0.95 추천: 낙하 시 사슬이 위로 붕 뜨는 현상 방지) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain|Physics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CharacterMotionFollow = 0.90f;

	/** 발 간격이 ChainLength보다 더 벌어졌을 때 고리를 늘리지 않고 고리 개수를 자동 보충해 쇠사슬 형태 유지 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain")
	bool bAutoAddLinksWhenStretched = true;

	/** 고리 1개가 X축으로 늘어날 수 있는 최대 배율 (1.0 = 절대 안 늘어남, 1.12 = 틈만 미세 보정) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain", meta = (ClampMin = "1.0", ClampMax = "2.0"))
	float MaxLinkStretchX = 1.12f;

	/** 한 프레임에 이 거리(cm) 이상 순간이동하면 물리를 리셋해 튕김 방지 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain|Physics", meta = (ClampMin = "20.0", ClampMax = "1000.0"))
	float TeleportResetDistance = 100.f;

	/** 에디터 뷰포트에서도 미리보기 갱신 여부 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ankle Chain")
	bool bUpdateInEditor = true;

	/** 외부(순간이동 직후 등)에서 수동으로 사슬 물리를 즉시 안정화하고 싶을 때 호출 가능 */
	UFUNCTION(BlueprintCallable, Category = "Ankle Chain")
	void ResetChainPhysics();

protected:
	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	USkeletalMeshComponent* ResolveTargetMesh() const;
	bool GetEndpointsWorld(USkeletalMeshComponent* MeshComp, FVector& OutStart, FVector& OutEnd, float& OutMeshScale) const;
	void InitializeParticles(const FVector& StartPos, const FVector& EndPos, float EffectiveLength, float MinZ);
	void StepVerlet(float DeltaTime, const FVector& StartPos, const FVector& EndPos, float EffectiveLength, float MinZ, float MaxZ);
	void UpdateLinkInstances(float MeshScale);

	TArray<FVector> Particles;
	TArray<FVector> PrevParticles;
	FVector PrevMidpoint = FVector::ZeroVector;
	bool bParticlesInitialized = false;
};
