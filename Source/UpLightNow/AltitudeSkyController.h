// AltitudeSkyController.h
// 고도(Z)에 따라 낮 -> (노을) -> 밤 -> 우주 배경으로 실시간 전환하는 스카이 컨트롤러.
// - play 맵의 기존 스카이 액터(DirectionalLight, SkyAtmosphere, SkyLight, ExponentialHeightFog, VolumetricCloud, SM_SkySphere)를
//   자동으로 찾아 제어하며, 시작 높이(Alpha=0)에서는 원래 맵의 낮 라이팅을 100% 그대로 유지함.
// - 블루프린트로 상속(예: BP_AltitudeSkyController)하거나 레벨에 직접 배치한 뒤,
//   디테일 패널에서 전환 스타일(TransitionStyle), 어두움 프리셋(DarknessPreset),
//   시작/끝 앵커(StartAnchorActor = 밑의 산, EndAnchorActor = 위의 신전), 에디터 미리보기(PreviewAlpha)를 자유롭게 선택 가능.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AltitudeSkyController.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;
class ASkyAtmosphere;
class ASkyLight;
class AVolumetricCloud;
class UCurveFloat;
class UDirectionalLightComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPostProcessComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** 고도 상승에 따른 하늘 전환 스타일 */
UENUM(BlueprintType)
enum class EAltitudeSkyStyle : uint8
{
	/** 낮 -> 노을(황혼) -> 밤하늘 -> 우주 순서로 드라마틱하게 전환 */
	SunsetToSpace UMETA(DisplayName = "낮 -> 노을 -> 밤 -> 우주"),

	/** 노을 없이 고도가 높아질수록 대기가 얇아지며 곧바로 짙은 밤/우주로 전환 */
	DirectAtmosphere UMETA(DisplayName = "낮 -> 대기권 돌파 -> 바로 우주")
};

/** 우주(최고 고도) 구간의 어두움/시인성 프리셋 */
UENUM(BlueprintType)
enum class EAltitudeDarknessPreset : uint8
{
	/** 꼭대기 우주 구간에서도 발판과 캐릭터가 잘 보이도록 은은한 푸른 달빛/환경광 유지 */
	Moonlit UMETA(DisplayName = "은은한 달빛 (시인성 유지)"),

	/** 주변을 꽤 어둡게 눌러 플레이어의 빛줄기(Beam)와 발광 오브젝트가 돋보이게 연출 */
	DarkSpace UMETA(DisplayName = "다크 우주 (빛줄기 강조)"),

	/** 아래 CustomSpaceLook 구조체의 모든 수치를 직접 제어 */
	Custom UMETA(DisplayName = "직접 커스텀")
};

/** 우주 구간(Alpha = 1) 최종 분위기 설정 (DarknessPreset == Custom일 때 직접 사용) */
USTRUCT(BlueprintType)
struct FAltitudeSpaceLookSettings
{
	GENERATED_BODY()

	/** SunsetToSpace 모드에서 밤/우주 구간 발판을 비추는 상단 달빛(MoonLight) 강도 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0"))
	float MoonLightIntensity = 2.6f;

	/** 달빛/별빛 색상 (차가운 청백색 추천) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look")
	FLinearColor MoonLightColor = FLinearColor(0.58f, 0.75f, 1.0f, 1.0f);

	/** 아래쪽 구름/대기에서 위로 올라오는 은은한 반사광 강도 (위로 올라가는 맵에서 오브젝트 아랫면 시인성 확보, 그림자 없음) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0"))
	float EarthBounceIntensity = 0.95f;

	/** 아래쪽 반사광(Earthshine) 색상 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look")
	FLinearColor EarthBounceColor = FLinearColor(0.45f, 0.62f, 0.92f, 1.0f);

	/** DirectAtmosphere 모드에서 우주 구간까지 남길 태양광 비율 (원본 대비 0~1) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DirectModeMinSunScale = 0.32f;

	/** DirectAtmosphere 모드 우주 구간 태양광 색상 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look")
	FLinearColor DirectModeSpaceSunColor = FLinearColor(0.65f, 0.78f, 1.0f, 1.0f);

	/** 우주 구간 SkyLight(환경광) 강도 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0"))
	float SpaceSkyLightIntensity = 1.1f;

	/** 우주 구간 SkyLight 색상 틴트 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look")
	FLinearColor SpaceSkyLightColor = FLinearColor(0.35f, 0.50f, 0.85f, 1.0f);

	/** 우주 구간 SkyLight 하단 반구 색상 (오브젝트 아랫면이 완전히 검게 죽지 않도록 은은한 푸른 반사광 유지) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look")
	FLinearColor SpaceLowerHemisphereColor = FLinearColor(0.22f, 0.32f, 0.52f, 1.0f);

	/** 우주 구간 SkyAtmosphere Rayleigh 산란 비율 (원본 대비, 0에 가까울수록 칠흑 같은 우주) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpaceRayleighScaleRatio = 0.02f;

	/** 우주 구간 SkyAtmosphere Mie 산란 비율 (원본 대비) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpaceMieScaleRatio = 0.02f;

	/** 우주 구간 SkyAtmosphere 최종 휘도 배율 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look")
	FLinearColor SpaceSkyLuminanceFactor = FLinearColor(0.008f, 0.012f, 0.03f, 1.0f);

	/** 우주 구간 SkyAtmosphere 하반구(지평선 아래 가상 지표면) 색상. 어두울수록 바다와 밤하늘 사이 밝은 띠가 줄어듦 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look")
	FLinearColor SpaceGroundAlbedo = FLinearColor(0.006f, 0.01f, 0.025f, 1.0f);

	/** 우주 구간 안개 밀도 비율 (원본 대비, 0.05~0.15 정도로 살짝 남기면 원거리 바다 끝선이 어두운 수평선에 자연스럽게 녹아듦) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpaceFogDensityRatio = 0.08f;

	/** 우주 구간 안개 최대 불투명도 비율 (원본 대비) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SpaceFogMaxOpacityRatio = 0.65f;

	/** 우주 구간 안개 색상 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look")
	FLinearColor SpaceFogColor = FLinearColor(0.006f, 0.01f, 0.025f, 1.0f);

	/** 우주 구간 Auto Exposure 노출 보정(EV). 음수일수록 어두워지며 자동 노출이 회색으로 끌어올리는 현상을 억제 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "-5.0", ClampMax = "3.0"))
	float SpaceExposureBias = 0.10f;

	/** 우주 구간 Auto Exposure 최소 밝기 하한 (EV100). 높을수록 어두운 장면에서 화면이 억지로 밝아지지 않음 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "-10.0", ClampMax = "10.0"))
	float SpaceAutoExposureMinEV100 = -0.5f;

	/** 우주 구간 Bloom 강도 (별빛과 빛줄기가 돋보이도록 조절) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float SpaceBloomIntensity = 0.75f;

	/** 우주 구간 별빛 밝기 배수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Space Look", meta = (ClampMin = "0.0"))
	float StarBrightnessMultiplier = 1.0f;
};

/** 노을 경유 모드(SunsetToSpace) 세부 설정 */
USTRUCT(BlueprintType)
struct FAltitudeSunsetSettings
{
	GENERATED_BODY()

	/** 노을이 가장 짙어지는 고도 진행도 (0~1) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sunset", meta = (ClampMin = "0.05", ClampMax = "0.8"))
	float SunsetPeakAlpha = 0.35f;

	/** 태양이 지고 완전한 밤하늘로 넘어가는 고도 진행도 (0~1) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sunset", meta = (ClampMin = "0.2", ClampMax = "0.95"))
	float NightStartAlpha = 0.62f;

	/** 노을 절정 시 태양 Pitch 각도 (도). 0에 가까울수록 지평선 바로 위 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sunset", meta = (ClampMin = "-45.0", ClampMax = "15.0"))
	float SunsetSunPitch = -2.5f;

	/** 밤/우주 구간 태양 Pitch 각도 (도). 양수면 지평선 아래로 태양을 내림 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sunset", meta = (ClampMin = "-10.0", ClampMax = "45.0"))
	float NightSunPitch = 12.0f;

	/** 노을 절정 시 태양광 색상 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sunset")
	FLinearColor SunsetSunColor = FLinearColor(1.0f, 0.44f, 0.16f, 1.0f);

	/** 노을 절정 시 안개 산란 색상 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sunset")
	FLinearColor SunsetFogColor = FLinearColor(0.85f, 0.35f, 0.18f, 1.0f);
};

/** 레벨 원본 스카이/조명 스냅샷 (Alpha=0 기준 및 에디터 미리보기 해제 시 복원용) */
USTRUCT()
struct FAltitudeSkyBaseline
{
	GENERATED_BODY()

	UPROPERTY()
	bool bValid = false;

	UPROPERTY()
	bool bHasSun = false;
	UPROPERTY()
	FRotator SunRotation = FRotator(-45.f, 0.f, 0.f);
	UPROPERTY()
	float SunIntensity = 10.f;
	UPROPERTY()
	FLinearColor SunColor = FLinearColor::White;
	UPROPERTY()
	bool bSunVisible = true;
	UPROPERTY()
	int32 SunForwardShadingPriority = 0;

	UPROPERTY()
	bool bHasAtmosphere = false;
	UPROPERTY()
	float RayleighScatteringScale = 0.0331f;
	UPROPERTY()
	float MieScatteringScale = 0.003996f;
	UPROPERTY()
	FLinearColor SkyLuminanceFactor = FLinearColor::White;
	UPROPERTY()
	bool bHasGroundAlbedo = false;
	UPROPERTY()
	FColor GroundAlbedo = FColor(170, 200, 200);

	UPROPERTY()
	bool bHasSkyLight = false;
	UPROPERTY()
	float SkyLightIntensity = 1.f;
	UPROPERTY()
	FLinearColor SkyLightColor = FLinearColor::White;
	UPROPERTY()
	FLinearColor LowerHemisphereColor = FLinearColor::Black;
	UPROPERTY()
	bool bSkyLightRealTimeCapture = true;

	UPROPERTY()
	bool bHasFog = false;
	UPROPERTY()
	float FogDensity = 0.02f;
	UPROPERTY()
	float SecondFogDensity = 0.f;
	UPROPERTY()
	float FogMaxOpacity = 1.f;
	UPROPERTY()
	FLinearColor FogInscatteringColor = FLinearColor(0.447f, 0.638f, 1.f, 1.f);
	UPROPERTY()
	FLinearColor FogDirectionalInscatteringColor = FLinearColor(0.25f, 0.25f, 0.125f, 1.f);

	UPROPERTY()
	bool bHasCloud = false;
	UPROPERTY()
	float CloudLayerHeight = 10.f;
	UPROPERTY()
	bool bCloudVisible = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAltitudeSkyUpdated, float, AltitudeAlpha, float, TrackedWorldZ);

UCLASS(Blueprintable)
class UPLIGHTNOW_API AAltitudeSkyController : public AActor
{
	GENERATED_BODY()

public:
	AAltitudeSkyController();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual bool ShouldTickIfViewportsOnly() const override;
	virtual void Tick(float DeltaTime) override;
	virtual void Destroyed() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	// ---------- 1. 취향 선택 (블루프린트 / 디테일 패널) ----------

	/** 하늘 전환 스타일 선택 (낮->노을->밤->우주 vs 낮->대기권 돌파->바로 우주) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Style")
	EAltitudeSkyStyle TransitionStyle = EAltitudeSkyStyle::SunsetToSpace;

	/** 우주(최고 고도) 구간의 어두움/시인성 프리셋 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Style")
	EAltitudeDarknessPreset DarknessPreset = EAltitudeDarknessPreset::Moonlit;

	/** DarknessPreset이 "직접 커스텀"일 때 사용하는 세부 우주 분위기 설정 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Style", meta = (EditCondition = "DarknessPreset == EAltitudeDarknessPreset::Custom"))
	FAltitudeSpaceLookSettings CustomSpaceLook;

	/** TransitionStyle이 "낮 -> 노을 -> 밤 -> 우주"일 때 사용하는 노을 구간 설정 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Style", meta = (EditCondition = "TransitionStyle == EAltitudeSkyStyle::SunsetToSpace"))
	FAltitudeSunsetSettings SunsetSettings;

	/** 밤/우주 구간 상단 달빛(MoonLight) 방향 (SunsetToSpace 모드에서 발판 시인성용) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Style")
	FRotator MoonLightRotation = FRotator(-55.f, -35.f, 0.f);

	/** 밤/우주 구간 하단 반사광(EarthBounce) 방향 (양수 Pitch = 아래에서 위로 비춰 오브젝트 아랫면을 자연스럽게 밝힘) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Style")
	FRotator EarthBounceRotation = FRotator(65.f, 145.f, 0.f);

	/** 달빛 그림자 투사 여부 (끄면 성능 유리, 켜면 입체감 상승) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Style")
	bool bMoonLightCastShadows = true;

	// ---------- 2. 시작(밑의 산) ~ 끝(위의 신전) 높이 범위 ----------

	/** 시작 기준 액터 (예: 가장 밑의 산). 지정하면 StartZ가 자동으로 맞춰집니다 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Altitude|Range")
	TObjectPtr<AActor> StartAnchorActor;

	/** 끝 기준 액터 (예: 가장 위의 신전 / Celestial_Map_Altar). 지정하면 EndZ가 자동으로 맞춰집니다 */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Altitude|Range")
	TObjectPtr<AActor> EndAnchorActor;

	/** 켜면 앵커 액터의 피벗 Z 대신 바운딩 박스 상단(꼭대기) Z를 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Range")
	bool bUseAnchorBoundsTop = false;

	/** StartAnchorActor 높이에 더할 오프셋 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Range")
	float StartZOffset = 0.f;

	/** EndAnchorActor 높이에 더할 오프셋 (cm) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Range")
	float EndZOffset = 0.f;

	/** 시작 높이 (cm, Alpha = 0). StartAnchorActor를 지정하면 에디터에서 자동 동기화되어 World Partition 스트리밍 중에도 유지됩니다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Range")
	float StartZ = 0.f;

	/** 끝 높이 (cm, Alpha = 1). EndAnchorActor를 지정하면 에디터에서 자동 동기화됩니다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Range")
	float EndZ = 30000.f;

	/** 고도 진행도(0~1)를 커스텀 곡선으로 매핑. 비워 두면 부드러운 SmoothStep 곡선 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Range")
	TObjectPtr<UCurveFloat> AltitudeCurve;

	/** 고도 급변(낙하, 순간이동, 긴급 탈출) 시 하늘이 따라오는 보간 속도 (0이면 즉시 반영) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Range", meta = (ClampMin = "0.0"))
	float InterpSpeed = 3.5f;

	/** 에디터 버튼: StartAnchorActor와 EndAnchorActor의 현재 위치에서 StartZ/EndZ를 즉시 다시 읽어옵니다 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Altitude|Range")
	void SyncHeightsFromAnchors();

	// ---------- 3. 에디터 실시간 미리보기 ----------

	/** 켜면 플레이하지 않고도 에디터 뷰포트에서 낮~우주 전환을 바로 확인 가능 (저장 전 꺼 두세요) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Preview")
	bool bPreviewInEditor = false;

	/** 켜면 아래 PreviewAlpha 슬라이더 대신 현재 에디터 뷰포트 카메라의 높이(Z)에 따라 자동으로 낮~우주 전환을 테스트 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Preview", meta = (EditCondition = "bPreviewInEditor"))
	bool bFollowEditorViewportCamera = false;

	/** 에디터 미리보기 고도 진행도 (0 = 밑의 산/낮, 0.35 = 노을, 0.65 = 밤, 1 = 위의 신전/우주) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Preview", meta = (ClampMin = "0.0", ClampMax = "1.0", UIMin = "0.0", UIMax = "1.0", EditCondition = "bPreviewInEditor && !bFollowEditorViewportCamera"))
	float PreviewAlpha = 0.f;

	// ---------- 4. 레벨 타깃 액터 (비워 두면 play 맵에서 자동 탐색) ----------

	/** 제어할 태양 DirectionalLight (비워 두면 레벨에서 자동 탐색) */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Altitude|Targets")
	TObjectPtr<ADirectionalLight> DirectionalLightActor;

	/** 제어할 SkyAtmosphere (비워 두면 레벨에서 자동 탐색) */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Altitude|Targets")
	TObjectPtr<ASkyAtmosphere> SkyAtmosphereActor;

	/** 제어할 SkyLight (비워 두면 레벨에서 자동 탐색) */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Altitude|Targets")
	TObjectPtr<ASkyLight> SkyLightActor;

	/** 제어할 ExponentialHeightFog (비워 두면 레벨에서 자동 탐색) */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Altitude|Targets")
	TObjectPtr<AExponentialHeightFog> HeightFogActor;

	/** 제어할 VolumetricCloud (비워 두면 레벨에서 자동 탐색) */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Altitude|Targets")
	TObjectPtr<AVolumetricCloud> VolumetricCloudActor;

	/** 레벨의 SM_SkySphere 액터 (비워 두면 자동 탐색, 별빛 돔 반경 안전 클램프에 사용) */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Altitude|Targets")
	TObjectPtr<AActor> SkySphereActor;

	/** 런타임 중 SkyLight 실시간 캡처를 켜서 하늘색 변화가 환경광에 자연스럽게 반영되도록 함 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Targets")
	bool bEnableRealTimeSkyLightCapture = true;

	/** 고도가 높아져 우주 구간에 가까워지면 구름(VolumetricCloud)을 서서히 얇게 만든 뒤 숨김 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Targets")
	bool bFadeOutCloudsInSpace = true;

	/** 구름이 얇아지기 시작하는 고도 진행도 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Targets", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bFadeOutCloudsInSpace"))
	float CloudFadeStartAlpha = 0.55f;

	/** 구름이 완전히 사라지는 고도 진행도 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Targets", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bFadeOutCloudsInSpace"))
	float CloudHideAlpha = 0.82f;

	/** 우주 구간에서 자동 노출(Auto Exposure)이 화면을 회색으로 밝히는 현상을 막고 Bloom을 조절 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Targets")
	bool bEnablePostProcessOverride = true;

	// ---------- 5. 별빛 & 우주 배경 ----------

	/** 내장 3레이어 프로시저럴 별빛 돔 활성화 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space")
	bool bEnableProceduralStars = true;

	/** 생성할 별 개수 (3개 색상 레이어로 자동 분배) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "0", ClampMax = "5000", EditCondition = "bEnableProceduralStars"))
	int32 StarCount = 650;

	/** 별 배치 랜덤 시드 (값을 바꾸면 별자리 배치가 바뀜) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (EditCondition = "bEnableProceduralStars"))
	int32 StarSeed = 42;

	/** 별빛 돔 기본 반경 (cm). 레벨의 SM_SkySphere가 더 작으면 자동으로 안쪽에 맞춥니다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "5000.0", EditCondition = "bEnableProceduralStars"))
	float StarDomeRadius = 90000.f;

	/** 별이 분포할 최소 고도각 (도). -25면 지평선 아래 살짝까지 별이 깔려 우주 느낌 강화 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "-90.0", ClampMax = "80.0", EditCondition = "bEnableProceduralStars"))
	float MinStarElevationDegrees = -25.f;

	/** 별 최소 크기 (반경 100,000cm 기준 스케일) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "0.05", EditCondition = "bEnableProceduralStars"))
	float StarMinScale = 0.45f;

	/** 별 최대 크기 (반경 100,000cm 기준 스케일) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "0.05", EditCondition = "bEnableProceduralStars"))
	float StarMaxScale = 1.9f;

	/** 별이 나타나기 시작하는 고도 진행도 (0~1) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StarAppearStartAlpha = 0.38f;

	/** 별이 최대 밝기에 도달하는 고도 진행도 (0~1) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StarFullAlpha = 0.82f;

	/** 별빛 기본 발광 강도 (M_LightToBlock의 Intensity 파라미터) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "0.0"))
	float StarBaseIntensity = 6.5f;

	/** 별 반짝임 속도 (0이면 반짝임 없음) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "0.0"))
	float StarTwinkleSpeed = 1.8f;

	/** 별 반짝임 폭 (0~0.8) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space", meta = (ClampMin = "0.0", ClampMax = "0.8"))
	float StarTwinkleAmount = 0.25f;

	/** 별빛 머티리얼 (기본 /Game/FX/M_LightToBlock: Color, Intensity, Fade 파라미터 사용) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space")
	TObjectPtr<UMaterialInterface> StarMaterial;

	/** 선택: 별도 제작한 우주/은하수 스카이돔 머티리얼을 넣으면 우주 구간에서 함께 페이드인됩니다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space")
	TObjectPtr<UMaterialInterface> CustomSpaceSkyMaterial;

	/** CustomSpaceSkyMaterial에서 투명도/밝기를 제어할 스칼라 파라미터 이름 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altitude|Stars & Space")
	FName CustomSpaceAlphaParamName = TEXT("SpaceAlpha");

	// ---------- 6. 블루프린트 제어 함수 & 이벤트 ----------

	/** 현재 보간된 고도 진행도 (0 = 밑의 산, 1 = 위의 신전) */
	UFUNCTION(BlueprintPure, Category = "Altitude")
	float GetCurrentAltitudeAlpha() const { return CurrentAlpha; }

	/** 현재 추적 중인 카메라/플레이어의 월드 Z 높이 */
	UFUNCTION(BlueprintPure, Category = "Altitude")
	float GetCurrentTrackedZ() const { return CurrentTrackedZ; }

	/** 런타임 또는 블루프린트에서 전환 스타일 즉시 변경 */
	UFUNCTION(BlueprintCallable, Category = "Altitude")
	void SetTransitionStyle(EAltitudeSkyStyle NewStyle);

	/** 런타임 또는 블루프린트에서 우주 밝기 프리셋 즉시 변경 */
	UFUNCTION(BlueprintCallable, Category = "Altitude")
	void SetDarknessPreset(EAltitudeDarknessPreset NewPreset);

	/** 고도 진행도가 변할 때 호출되는 블루프린트 이벤트 (우주 BGM 페이드인 등 추가 연출용) */
	UFUNCTION(BlueprintImplementableEvent, Category = "Altitude|Events")
	void OnAltitudeAlphaChanged(float AltitudeAlpha, float TrackedWorldZ);

	/** 다른 블루프린트/컴포넌트에서도 바인딩할 수 있는 고도 변경 델리게이트 */
	UPROPERTY(BlueprintAssignable, Category = "Altitude|Events")
	FOnAltitudeSkyUpdated OnAltitudeChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	/** 밤/우주 구간 발판 시인성을 위한 상단 달빛 (대기 산란에 영향 주지 않음) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UDirectionalLightComponent> MoonLightComponent;

	/** 아래 구름/지구에서 위로 올라오는 그림자 없는 은은한 반사광 (오브젝트 아랫면 시인성 보강) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UDirectionalLightComponent> EarthBounceLightComponent;

	/** 우주 구간 Auto Exposure 보정 및 Bloom 연출용 Unbound 포스트 프로세스 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPostProcessComponent> PostProcessComponent;

	/** 카메라 위치를 따라다니는 별빛/우주 돔 루트 (월드 회전 고정) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> StarDomeRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> CoolStarsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> WhiteStarsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UInstancedStaticMeshComponent> WarmStarsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CustomSpaceDome;

private:
	void ResolveTargetActors();
	void CaptureBaseline();
	void RestoreBaseline();
	FAltitudeSpaceLookSettings GetActiveSpaceLook() const;

	void BuildProceduralStars();
	void SetupCustomSpaceDome();
	float ComputeEffectiveStarDomeRadius() const;
	FVector GetTrackedCameraLocation() const;
	float ComputeTargetAlphaFromZ(float WorldZ) const;

	void ApplyAltitudeState(float Alpha, float TimeSeconds);
	void UpdateStarMaterials(float StarAlpha, float StarBrightnessMul, float TimeSeconds);
	void HideInternalVisuals();
#if WITH_EDITOR
	bool GetEditorViewportCameraLocation(FVector& OutLocation) const;
#endif

	/** 원본 스카이/조명 스냅샷 (에디터 미리보기 상태로 PIE를 눌러도 원본 낮 설정이 보존되도록 직렬화) */
	UPROPERTY()
	FAltitudeSkyBaseline Baseline;

	UPROPERTY()
	bool bPreviewWasActive = false;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> StarSphereMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> SkyDomeMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CoolStarsMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WhiteStarsMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WarmStarsMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CustomSpaceDomeMID;

	bool bStarsBuilt = false;
	int32 BuiltStarCount = -1;
	int32 BuiltStarSeed = 0;
	float BuiltStarRadius = 0.f;
	float BuiltMinElevation = 0.f;
	float BuiltStarMinScale = 0.f;
	float BuiltStarMaxScale = 0.f;

	float CurrentAlpha = 0.f;
	float CurrentTrackedZ = 0.f;
	float LastBroadcastAlpha = -1.f;
	float LastSkyLightRecaptureAlpha = -1.f;
	float TwinkleElapsed = 0.f;
};
