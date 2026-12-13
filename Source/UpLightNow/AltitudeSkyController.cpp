// AltitudeSkyController.cpp

#include "AltitudeSkyController.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
#include "Editor.h"
#include "LevelEditorViewport.h"
#endif

namespace
{
	void ConfigureStarISM(UInstancedStaticMeshComponent* ISM)
	{
		if (!ISM)
		{
			return;
		}
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->SetGenerateOverlapEvents(false);
		ISM->SetCastShadow(false);
		ISM->bAffectDynamicIndirectLighting = false;
		ISM->bAffectDistanceFieldLighting = false;
		ISM->bReceivesDecals = false;
		ISM->bVisibleInRayTracing = false;
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetBoundsScale(1000.f);
		ISM->SetVisibility(false);
	}

	float GetAnchorWorldZ(const AActor* Anchor, bool bUseBoundsTop)
	{
		if (!Anchor)
		{
			return 0.f;
		}
		if (bUseBoundsTop)
		{
			FVector Origin = FVector::ZeroVector;
			FVector Extent = FVector::ZeroVector;
			Anchor->GetActorBounds(false, Origin, Extent);
			return Origin.Z + Extent.Z;
		}
		return Anchor->GetActorLocation().Z;
	}
}

AAltitudeSkyController::AAltitudeSkyController()
{
	PrimaryActorTick.bCanEverTick = true;
	SetCanBeDamaged(false);

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	// 밤/우주 구간 상단 달빛 (SkyAtmosphere에 영향을 주지 않고 발판/캐릭터만 부드럽게 비춤, Priority = 1)
	MoonLightComponent = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("MoonLightComponent"));
	MoonLightComponent->SetupAttachment(SceneRoot);
	MoonLightComponent->SetMobility(EComponentMobility::Movable);
	MoonLightComponent->SetUsingAbsoluteRotation(true);
	MoonLightComponent->SetWorldRotation(MoonLightRotation);
	MoonLightComponent->SetAtmosphereSunLight(false);
	MoonLightComponent->SetForwardShadingPriority(1);
	MoonLightComponent->SetIntensity(0.f);
	MoonLightComponent->SetLightColor(FLinearColor(0.58f, 0.75f, 1.0f, 1.0f));
	MoonLightComponent->SetCastShadows(bMoonLightCastShadows);
	MoonLightComponent->SetVisibility(false);

	// 아래쪽 구름/대기에서 위로 올라오는 은은한 반사광 (그림자 없음, 낮은 스페큘러, Priority = 0)
	EarthBounceLightComponent = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("EarthBounceLightComponent"));
	EarthBounceLightComponent->SetupAttachment(SceneRoot);
	EarthBounceLightComponent->SetMobility(EComponentMobility::Movable);
	EarthBounceLightComponent->SetUsingAbsoluteRotation(true);
	EarthBounceLightComponent->SetWorldRotation(EarthBounceRotation);
	EarthBounceLightComponent->SetAtmosphereSunLight(false);
	EarthBounceLightComponent->SetForwardShadingPriority(0);
	EarthBounceLightComponent->SetCastShadows(false);
	EarthBounceLightComponent->SpecularScale = 0.2f;
	EarthBounceLightComponent->SetIntensity(0.f);
	EarthBounceLightComponent->SetLightColor(FLinearColor(0.45f, 0.62f, 0.92f, 1.0f));
	EarthBounceLightComponent->SetVisibility(false);

	// 우주 구간 자동 노출(Auto Exposure) 억제 & Bloom 보정용
	PostProcessComponent = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcessComponent"));
	PostProcessComponent->SetupAttachment(SceneRoot);
	PostProcessComponent->bUnbound = true;
	PostProcessComponent->Priority = 10.f;
	PostProcessComponent->BlendWeight = 0.f;
	PostProcessComponent->bEnabled = false;

	// 카메라 위치를 따라가는 별빛/우주 돔 (회전은 월드 고정으로 별자리가 안정적으로 유지됨)
	StarDomeRoot = CreateDefaultSubobject<USceneComponent>(TEXT("StarDomeRoot"));
	StarDomeRoot->SetupAttachment(SceneRoot);
	StarDomeRoot->SetUsingAbsoluteLocation(true);
	StarDomeRoot->SetUsingAbsoluteRotation(true);
	StarDomeRoot->SetUsingAbsoluteScale(true);

	CoolStarsISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("CoolStarsISM"));
	CoolStarsISM->SetupAttachment(StarDomeRoot);
	ConfigureStarISM(CoolStarsISM);

	WhiteStarsISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WhiteStarsISM"));
	WhiteStarsISM->SetupAttachment(StarDomeRoot);
	ConfigureStarISM(WhiteStarsISM);

	WarmStarsISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WarmStarsISM"));
	WarmStarsISM->SetupAttachment(StarDomeRoot);
	ConfigureStarISM(WarmStarsISM);

	CustomSpaceDome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CustomSpaceDome"));
	CustomSpaceDome->SetupAttachment(StarDomeRoot);
	CustomSpaceDome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CustomSpaceDome->SetGenerateOverlapEvents(false);
	CustomSpaceDome->SetCastShadow(false);
	CustomSpaceDome->bAffectDynamicIndirectLighting = false;
	CustomSpaceDome->bAffectDistanceFieldLighting = false;
	CustomSpaceDome->bReceivesDecals = false;
	CustomSpaceDome->bVisibleInRayTracing = false;
	CustomSpaceDome->SetCanEverAffectNavigation(false);
	CustomSpaceDome->SetBoundsScale(1000.f);
	CustomSpaceDome->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereFinder.Succeeded())
	{
		StarSphereMesh = SphereFinder.Object;
		CoolStarsISM->SetStaticMesh(StarSphereMesh);
		WhiteStarsISM->SetStaticMesh(StarSphereMesh);
		WarmStarsISM->SetStaticMesh(StarSphereMesh);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SkySphereFinder(TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"));
	if (SkySphereFinder.Succeeded())
	{
		SkyDomeMesh = SkySphereFinder.Object;
		CustomSpaceDome->SetStaticMesh(SkyDomeMesh);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> StarMatFinder(TEXT("/Game/FX/M_LightToBlock.M_LightToBlock"));
	if (StarMatFinder.Succeeded())
	{
		StarMaterial = StarMatFinder.Object;
	}
}

void AAltitudeSkyController::SyncHeightsFromAnchors()
{
	if (StartAnchorActor)
	{
		StartZ = GetAnchorWorldZ(StartAnchorActor, bUseAnchorBoundsTop) + StartZOffset;
	}
	if (EndAnchorActor)
	{
		EndZ = GetAnchorWorldZ(EndAnchorActor, bUseAnchorBoundsTop) + EndZOffset;
	}
}

void AAltitudeSkyController::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	const UWorld* World = GetWorld();
	if (!World || World->IsGameWorld())
	{
		return;
	}

	// 에디터에서 산/신전 앵커가 지정되어 있으면 Z 좌표를 자동 캐싱 (World Partition 스트리밍 대비)
	SyncHeightsFromAnchors();

	if (MoonLightComponent)
	{
		MoonLightComponent->SetWorldRotation(MoonLightRotation);
		MoonLightComponent->SetCastShadows(bMoonLightCastShadows);
	}
	if (EarthBounceLightComponent)
	{
		EarthBounceLightComponent->SetWorldRotation(EarthBounceRotation);
	}

	if (bPreviewInEditor)
	{
		ResolveTargetActors();
		if (!Baseline.bValid)
		{
			CaptureBaseline();
		}

		SetupCustomSpaceDome();
		BuildProceduralStars();

		FVector PreviewCenter(GetActorLocation().X, GetActorLocation().Y, FMath::Lerp(StartZ, EndZ, FMath::Clamp(PreviewAlpha, 0.f, 1.f)));
		float InitialPreviewAlpha = FMath::Clamp(PreviewAlpha, 0.f, 1.f);

#if WITH_EDITOR
		if (bFollowEditorViewportCamera && GetEditorViewportCameraLocation(PreviewCenter))
		{
			CurrentTrackedZ = PreviewCenter.Z;
			InitialPreviewAlpha = ComputeTargetAlphaFromZ(CurrentTrackedZ);
		}
#endif

		if (StarDomeRoot)
		{
			StarDomeRoot->SetWorldLocation(PreviewCenter);
			StarDomeRoot->SetWorldRotation(FRotator::ZeroRotator);
		}

		CurrentAlpha = InitialPreviewAlpha;
		ApplyAltitudeState(CurrentAlpha, 0.f);
		bPreviewWasActive = true;
	}
	else
	{
		if (bPreviewWasActive)
		{
			ResolveTargetActors();
			RestoreBaseline();
			Baseline.bValid = false;
			bPreviewWasActive = false;
		}
		HideInternalVisuals();
	}
}

#if WITH_EDITOR
void AAltitudeSkyController::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	const FName PropName = PropertyChangedEvent.GetPropertyName();
	if (PropName == GET_MEMBER_NAME_CHECKED(AAltitudeSkyController, StartAnchorActor) ||
		PropName == GET_MEMBER_NAME_CHECKED(AAltitudeSkyController, EndAnchorActor) ||
		PropName == GET_MEMBER_NAME_CHECKED(AAltitudeSkyController, StartZOffset) ||
		PropName == GET_MEMBER_NAME_CHECKED(AAltitudeSkyController, EndZOffset) ||
		PropName == GET_MEMBER_NAME_CHECKED(AAltitudeSkyController, bUseAnchorBoundsTop))
	{
		SyncHeightsFromAnchors();
	}
}
#endif

void AAltitudeSkyController::Destroyed()
{
	const UWorld* World = GetWorld();
	if (World && !World->IsGameWorld() && bPreviewWasActive && Baseline.bValid)
	{
		ResolveTargetActors();
		RestoreBaseline();
		Baseline.bValid = false;
		bPreviewWasActive = false;
	}

	Super::Destroyed();
}

void AAltitudeSkyController::BeginPlay()
{
	Super::BeginPlay();

	ResolveTargetActors();

	// 에디터 미리보기를 켠 채 PIE에 진입했더라도, 미리 저장해 둔 원본 Baseline이 있으면 그것을 기준으로 복원 후 시작
	if (Baseline.bValid && bPreviewWasActive)
	{
		RestoreBaseline();
	}
	else
	{
		CaptureBaseline();
	}

	// 런타임에 앵커 액터들이 현재 로드되어 있다면 최신 높이로 한 번 동기화
	SyncHeightsFromAnchors();

	if (bEnableRealTimeSkyLightCapture && SkyLightActor)
	{
		if (USkyLightComponent* SkyLightComp = SkyLightActor->GetLightComponent())
		{
			SkyLightComp->bRealTimeCapture = true;
			SkyLightComp->MarkRenderStateDirty();
		}
	}

	if (MoonLightComponent)
	{
		MoonLightComponent->SetWorldRotation(MoonLightRotation);
		MoonLightComponent->SetCastShadows(bMoonLightCastShadows);
	}
	if (EarthBounceLightComponent)
	{
		EarthBounceLightComponent->SetWorldRotation(EarthBounceRotation);
	}

	SetupCustomSpaceDome();
	BuildProceduralStars();

	// 시작 프레임에 카메라 높이로 즉시 스냅
	const FVector InitialCamLoc = GetTrackedCameraLocation();
	CurrentTrackedZ = InitialCamLoc.Z;
	CurrentAlpha = ComputeTargetAlphaFromZ(CurrentTrackedZ);

	if (StarDomeRoot)
	{
		StarDomeRoot->SetWorldLocation(InitialCamLoc);
		StarDomeRoot->SetWorldRotation(FRotator::ZeroRotator);
	}

	ApplyAltitudeState(CurrentAlpha, 0.f);
	LastBroadcastAlpha = CurrentAlpha;
	OnAltitudeAlphaChanged(CurrentAlpha, CurrentTrackedZ);
	OnAltitudeChanged.Broadcast(CurrentAlpha, CurrentTrackedZ);
}

void AAltitudeSkyController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Baseline.bValid)
	{
		RestoreBaseline();
	}
	Super::EndPlay(EndPlayReason);
}

bool AAltitudeSkyController::ShouldTickIfViewportsOnly() const
{
	return bPreviewInEditor && bFollowEditorViewportCamera;
}

#if WITH_EDITOR
bool AAltitudeSkyController::GetEditorViewportCameraLocation(FVector& OutLocation) const
{
	if (GCurrentLevelEditingViewportClient && GCurrentLevelEditingViewportClient->IsPerspective())
	{
		OutLocation = GCurrentLevelEditingViewportClient->GetViewLocation();
		return true;
	}
	if (GEditor)
	{
		for (FLevelEditorViewportClient* ViewportClient : GEditor->GetLevelViewportClients())
		{
			if (ViewportClient && ViewportClient->IsPerspective())
			{
				OutLocation = ViewportClient->GetViewLocation();
				return true;
			}
		}
	}
	return false;
}
#endif

void AAltitudeSkyController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const UWorld* World = GetWorld();
	if (World && !World->IsGameWorld())
	{
#if WITH_EDITOR
		if (bPreviewInEditor && bFollowEditorViewportCamera)
		{
			ResolveTargetActors();
			if (!Baseline.bValid)
			{
				CaptureBaseline();
			}
			SetupCustomSpaceDome();
			BuildProceduralStars();

			FVector EditorCamLoc = GetActorLocation();
			if (GetEditorViewportCameraLocation(EditorCamLoc))
			{
				CurrentTrackedZ = EditorCamLoc.Z;
				if (StarDomeRoot)
				{
					StarDomeRoot->SetWorldLocation(EditorCamLoc);
					StarDomeRoot->SetWorldRotation(FRotator::ZeroRotator);
				}

				const float TargetAlpha = ComputeTargetAlphaFromZ(CurrentTrackedZ);
				if (InterpSpeed > KINDA_SMALL_NUMBER)
				{
					CurrentAlpha = FMath::FInterpTo(CurrentAlpha, TargetAlpha, DeltaTime, InterpSpeed);
				}
				else
				{
					CurrentAlpha = TargetAlpha;
				}

				TwinkleElapsed += DeltaTime;
				ApplyAltitudeState(CurrentAlpha, TwinkleElapsed);
				bPreviewWasActive = true;
			}
		}
#endif
		return;
	}

	TwinkleElapsed += DeltaTime;

	const FVector CamLoc = GetTrackedCameraLocation();
	CurrentTrackedZ = CamLoc.Z;

	if (StarDomeRoot)
	{
		StarDomeRoot->SetWorldLocation(CamLoc);
		StarDomeRoot->SetWorldRotation(FRotator::ZeroRotator);
	}

	const float TargetAlpha = ComputeTargetAlphaFromZ(CurrentTrackedZ);
	if (InterpSpeed > KINDA_SMALL_NUMBER)
	{
		CurrentAlpha = FMath::FInterpTo(CurrentAlpha, TargetAlpha, DeltaTime, InterpSpeed);
	}
	else
	{
		CurrentAlpha = TargetAlpha;
	}

	ApplyAltitudeState(CurrentAlpha, TwinkleElapsed);

	if (FMath::Abs(CurrentAlpha - LastBroadcastAlpha) >= 0.002f)
	{
		LastBroadcastAlpha = CurrentAlpha;
		OnAltitudeAlphaChanged(CurrentAlpha, CurrentTrackedZ);
		OnAltitudeChanged.Broadcast(CurrentAlpha, CurrentTrackedZ);
	}
}

void AAltitudeSkyController::SetTransitionStyle(EAltitudeSkyStyle NewStyle)
{
	if (TransitionStyle != NewStyle)
	{
		TransitionStyle = NewStyle;
		ApplyAltitudeState(CurrentAlpha, TwinkleElapsed);
	}
}

void AAltitudeSkyController::SetDarknessPreset(EAltitudeDarknessPreset NewPreset)
{
	if (DarknessPreset != NewPreset)
	{
		DarknessPreset = NewPreset;
		ApplyAltitudeState(CurrentAlpha, TwinkleElapsed);
	}
}

void AAltitudeSkyController::ResolveTargetActors()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!DirectionalLightActor)
	{
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			if (ADirectionalLight* Light = *It)
			{
				DirectionalLightActor = Light;
				break;
			}
		}
	}

	if (!SkyAtmosphereActor)
	{
		for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
		{
			if (ASkyAtmosphere* Atmo = *It)
			{
				SkyAtmosphereActor = Atmo;
				break;
			}
		}
	}

	if (!SkyLightActor)
	{
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			if (ASkyLight* SkyL = *It)
			{
				SkyLightActor = SkyL;
				break;
			}
		}
	}

	if (!HeightFogActor)
	{
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			if (AExponentialHeightFog* Fog = *It)
			{
				HeightFogActor = Fog;
				break;
			}
		}
	}

	if (!VolumetricCloudActor)
	{
		for (TActorIterator<AVolumetricCloud> It(World); It; ++It)
		{
			if (AVolumetricCloud* Cloud = *It)
			{
				VolumetricCloudActor = Cloud;
				break;
			}
		}
	}

	if (!SkySphereActor)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Candidate = *It;
			if (!Candidate || Candidate == this)
			{
				continue;
			}
			const FString Name = Candidate->GetName();
			if (Name.Contains(TEXT("SkySphere")) || Name.Contains(TEXT("Sky_Sphere")))
			{
				SkySphereActor = Candidate;
				break;
			}
			if (UStaticMeshComponent* SMC = Candidate->FindComponentByClass<UStaticMeshComponent>())
			{
				if (SMC->GetStaticMesh() && SMC->GetStaticMesh()->GetName().Contains(TEXT("SkySphere")))
				{
					SkySphereActor = Candidate;
					break;
				}
			}
		}
	}
}

void AAltitudeSkyController::CaptureBaseline()
{
	Baseline = FAltitudeSkyBaseline();

	if (DirectionalLightActor)
	{
		if (UDirectionalLightComponent* SunComp = DirectionalLightActor->FindComponentByClass<UDirectionalLightComponent>())
		{
			Baseline.bHasSun = true;
			Baseline.SunRotation = DirectionalLightActor->GetActorRotation();
			Baseline.SunIntensity = SunComp->Intensity;
			Baseline.SunColor = SunComp->GetLightColor();
			Baseline.bSunVisible = SunComp->IsVisible();
			Baseline.SunForwardShadingPriority = SunComp->ForwardShadingPriority;
		}
	}

	if (SkyAtmosphereActor)
	{
		if (USkyAtmosphereComponent* AtmoComp = SkyAtmosphereActor->GetComponent())
		{
			Baseline.bHasAtmosphere = true;
			Baseline.RayleighScatteringScale = AtmoComp->RayleighScatteringScale;
			Baseline.MieScatteringScale = AtmoComp->MieScatteringScale;
			Baseline.SkyLuminanceFactor = AtmoComp->SkyLuminanceFactor;
			Baseline.bHasGroundAlbedo = true;
			Baseline.GroundAlbedo = AtmoComp->GroundAlbedo;
		}
	}

	if (SkyLightActor)
	{
		if (USkyLightComponent* SkyLightComp = SkyLightActor->GetLightComponent())
		{
			Baseline.bHasSkyLight = true;
			Baseline.SkyLightIntensity = SkyLightComp->Intensity;
			Baseline.SkyLightColor = SkyLightComp->GetLightColor();
			Baseline.LowerHemisphereColor = SkyLightComp->LowerHemisphereColor;
			Baseline.bSkyLightRealTimeCapture = SkyLightComp->bRealTimeCapture;
		}
	}

	if (HeightFogActor)
	{
		if (UExponentialHeightFogComponent* FogComp = HeightFogActor->GetComponent())
		{
			Baseline.bHasFog = true;
			Baseline.FogDensity = FogComp->FogDensity;
			Baseline.SecondFogDensity = FogComp->SecondFogData.FogDensity;
			Baseline.FogMaxOpacity = FogComp->FogMaxOpacity;
			Baseline.FogInscatteringColor = FogComp->FogInscatteringLuminance;
			Baseline.FogDirectionalInscatteringColor = FogComp->DirectionalInscatteringLuminance;
		}
	}

	if (VolumetricCloudActor)
	{
		if (UVolumetricCloudComponent* CloudComp = VolumetricCloudActor->FindComponentByClass<UVolumetricCloudComponent>())
		{
			Baseline.bHasCloud = true;
			Baseline.CloudLayerHeight = CloudComp->LayerHeight;
			Baseline.bCloudVisible = CloudComp->IsVisible();
		}
	}

	Baseline.bValid = true;
}

void AAltitudeSkyController::RestoreBaseline()
{
	if (!Baseline.bValid)
	{
		return;
	}

	if (Baseline.bHasSun && DirectionalLightActor)
	{
		DirectionalLightActor->SetActorRotation(Baseline.SunRotation);
		if (UDirectionalLightComponent* SunComp = DirectionalLightActor->FindComponentByClass<UDirectionalLightComponent>())
		{
			SunComp->SetIntensity(Baseline.SunIntensity);
			SunComp->SetLightColor(Baseline.SunColor);
			SunComp->SetVisibility(Baseline.bSunVisible);
			SunComp->SetForwardShadingPriority(Baseline.SunForwardShadingPriority);
		}
	}

	if (Baseline.bHasAtmosphere && SkyAtmosphereActor)
	{
		if (USkyAtmosphereComponent* AtmoComp = SkyAtmosphereActor->GetComponent())
		{
			AtmoComp->SetRayleighScatteringScale(Baseline.RayleighScatteringScale);
			AtmoComp->SetMieScatteringScale(Baseline.MieScatteringScale);
			AtmoComp->SetSkyLuminanceFactor(Baseline.SkyLuminanceFactor);
			if (Baseline.bHasGroundAlbedo)
			{
				AtmoComp->SetGroundAlbedo(Baseline.GroundAlbedo);
			}
		}
	}

	if (Baseline.bHasSkyLight && SkyLightActor)
	{
		if (USkyLightComponent* SkyLightComp = SkyLightActor->GetLightComponent())
		{
			SkyLightComp->SetIntensity(Baseline.SkyLightIntensity);
			SkyLightComp->SetLightColor(Baseline.SkyLightColor);
			SkyLightComp->SetLowerHemisphereColor(Baseline.LowerHemisphereColor);
			SkyLightComp->bRealTimeCapture = Baseline.bSkyLightRealTimeCapture;
			SkyLightComp->MarkRenderStateDirty();
		}
	}

	if (Baseline.bHasFog && HeightFogActor)
	{
		if (UExponentialHeightFogComponent* FogComp = HeightFogActor->GetComponent())
		{
			FogComp->SetFogDensity(Baseline.FogDensity);
			FogComp->SetSecondFogDensity(Baseline.SecondFogDensity);
			FogComp->SetFogMaxOpacity(Baseline.FogMaxOpacity);
			FogComp->SetFogInscatteringColor(Baseline.FogInscatteringColor);
			FogComp->SetDirectionalInscatteringColor(Baseline.FogDirectionalInscatteringColor);
		}
	}

	if (Baseline.bHasCloud && VolumetricCloudActor)
	{
		if (UVolumetricCloudComponent* CloudComp = VolumetricCloudActor->FindComponentByClass<UVolumetricCloudComponent>())
		{
			CloudComp->SetLayerHeight(Baseline.CloudLayerHeight);
			CloudComp->SetVisibility(Baseline.bCloudVisible);
		}
	}

	HideInternalVisuals();
}

void AAltitudeSkyController::HideInternalVisuals()
{
	if (MoonLightComponent)
	{
		MoonLightComponent->SetIntensity(0.f);
		MoonLightComponent->SetVisibility(false);
	}
	if (EarthBounceLightComponent)
	{
		EarthBounceLightComponent->SetIntensity(0.f);
		EarthBounceLightComponent->SetVisibility(false);
	}
	if (PostProcessComponent)
	{
		PostProcessComponent->BlendWeight = 0.f;
		PostProcessComponent->bEnabled = false;
	}
	if (CoolStarsISM)
	{
		CoolStarsISM->SetVisibility(false);
	}
	if (WhiteStarsISM)
	{
		WhiteStarsISM->SetVisibility(false);
	}
	if (WarmStarsISM)
	{
		WarmStarsISM->SetVisibility(false);
	}
	if (CustomSpaceDome)
	{
		CustomSpaceDome->SetVisibility(false);
	}
}

FAltitudeSpaceLookSettings AAltitudeSkyController::GetActiveSpaceLook() const
{
	if (DarknessPreset == EAltitudeDarknessPreset::Custom)
	{
		return CustomSpaceLook;
	}

	FAltitudeSpaceLookSettings Look;

	if (DarknessPreset == EAltitudeDarknessPreset::DarkSpace)
	{
		// 다크 우주 (빛줄기 강조): 주변을 어둡게 누르되 오브젝트 윤곽/아랫면은 은은히 식별 가능
		Look.MoonLightIntensity = 0.95f;
		Look.MoonLightColor = FLinearColor(0.48f, 0.65f, 1.0f, 1.0f);
		Look.EarthBounceIntensity = 0.35f;
		Look.EarthBounceColor = FLinearColor(0.32f, 0.45f, 0.78f, 1.0f);
		Look.DirectModeMinSunScale = 0.12f;
		Look.DirectModeSpaceSunColor = FLinearColor(0.50f, 0.65f, 1.0f, 1.0f);
		Look.SpaceSkyLightIntensity = 0.35f;
		Look.SpaceSkyLightColor = FLinearColor(0.22f, 0.34f, 0.72f, 1.0f);
		Look.SpaceLowerHemisphereColor = FLinearColor(0.06f, 0.09f, 0.18f, 1.0f);
		Look.SpaceRayleighScaleRatio = 0.005f;
		Look.SpaceMieScaleRatio = 0.005f;
		Look.SpaceSkyLuminanceFactor = FLinearColor(0.002f, 0.004f, 0.012f, 1.0f);
		Look.SpaceGroundAlbedo = FLinearColor(0.002f, 0.004f, 0.01f, 1.0f);
		Look.SpaceFogDensityRatio = 0.05f;
		Look.SpaceFogMaxOpacityRatio = 0.55f;
		Look.SpaceFogColor = FLinearColor(0.002f, 0.004f, 0.012f, 1.0f);
		Look.SpaceExposureBias = -0.75f;
		Look.SpaceAutoExposureMinEV100 = 0.4f;
		Look.SpaceBloomIntensity = 0.95f;
		Look.StarBrightnessMultiplier = 1.25f;
	}
	else
	{
		// 은은한 달빛 (시인성 유지): 깊은 우주 하늘은 유지하면서 상단/하단 오브젝트 모두 자연스럽게 잘 보임
		Look.MoonLightIntensity = 2.6f;
		Look.MoonLightColor = FLinearColor(0.58f, 0.75f, 1.0f, 1.0f);
		Look.EarthBounceIntensity = 0.95f;
		Look.EarthBounceColor = FLinearColor(0.45f, 0.62f, 0.92f, 1.0f);
		Look.DirectModeMinSunScale = 0.32f;
		Look.DirectModeSpaceSunColor = FLinearColor(0.68f, 0.80f, 1.0f, 1.0f);
		Look.SpaceSkyLightIntensity = 1.1f;
		Look.SpaceSkyLightColor = FLinearColor(0.35f, 0.50f, 0.85f, 1.0f);
		Look.SpaceLowerHemisphereColor = FLinearColor(0.22f, 0.32f, 0.52f, 1.0f);
		Look.SpaceRayleighScaleRatio = 0.025f;
		Look.SpaceMieScaleRatio = 0.02f;
		Look.SpaceSkyLuminanceFactor = FLinearColor(0.01f, 0.016f, 0.04f, 1.0f);
		Look.SpaceGroundAlbedo = FLinearColor(0.006f, 0.01f, 0.025f, 1.0f);
		Look.SpaceFogDensityRatio = 0.08f;
		Look.SpaceFogMaxOpacityRatio = 0.65f;
		Look.SpaceFogColor = FLinearColor(0.006f, 0.01f, 0.025f, 1.0f);
		Look.SpaceExposureBias = 0.10f;
		Look.SpaceAutoExposureMinEV100 = -0.5f;
		Look.SpaceBloomIntensity = 0.75f;
		Look.StarBrightnessMultiplier = 1.0f;
	}

	return Look;
}

float AAltitudeSkyController::ComputeEffectiveStarDomeRadius() const
{
	float Radius = FMath::Max(StarDomeRadius, 5000.f);

	if (SkySphereActor)
	{
		FVector Origin = FVector::ZeroVector;
		FVector Extent = FVector::ZeroVector;
		SkySphereActor->GetActorBounds(false, Origin, Extent);
		const float SkyRadius = Extent.GetMin();
		if (SkyRadius > 10000.f)
		{
			// SM_SkySphere 안쪽 80% 이내로 유지해 불투명 스카이 스피어에 가려지지 않도록 함
			Radius = FMath::Min(Radius, SkyRadius * 0.80f);
		}
	}

	return Radius;
}

void AAltitudeSkyController::BuildProceduralStars()
{
	if (!CoolStarsISM || !WhiteStarsISM || !WarmStarsISM)
	{
		return;
	}

	if (!bEnableProceduralStars || StarCount <= 0 || !StarSphereMesh)
	{
		CoolStarsISM->ClearInstances();
		WhiteStarsISM->ClearInstances();
		WarmStarsISM->ClearInstances();
		bStarsBuilt = false;
		return;
	}

	const float EffectiveRadius = ComputeEffectiveStarDomeRadius();

	// 머티리얼 MID 준비 (파라미터: Color, Intensity, Fade)
	if (StarMaterial)
	{
		if (!CoolStarsMID || CoolStarsMID->Parent != StarMaterial)
		{
			CoolStarsMID = UMaterialInstanceDynamic::Create(StarMaterial, this);
			CoolStarsMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.62f, 0.80f, 1.0f, 1.0f));
			CoolStarsMID->SetScalarParameterValue(TEXT("Fade"), 0.f);
			CoolStarsMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
			CoolStarsISM->SetMaterial(0, CoolStarsMID);
		}
		if (!WhiteStarsMID || WhiteStarsMID->Parent != StarMaterial)
		{
			WhiteStarsMID = UMaterialInstanceDynamic::Create(StarMaterial, this);
			WhiteStarsMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.96f, 0.98f, 1.0f, 1.0f));
			WhiteStarsMID->SetScalarParameterValue(TEXT("Fade"), 0.f);
			WhiteStarsMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
			WhiteStarsISM->SetMaterial(0, WhiteStarsMID);
		}
		if (!WarmStarsMID || WarmStarsMID->Parent != StarMaterial)
		{
			WarmStarsMID = UMaterialInstanceDynamic::Create(StarMaterial, this);
			WarmStarsMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.84f, 0.56f, 1.0f));
			WarmStarsMID->SetScalarParameterValue(TEXT("Fade"), 0.f);
			WarmStarsMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
			WarmStarsISM->SetMaterial(0, WarmStarsMID);
		}
	}

	const bool bNeedsRebuild = !bStarsBuilt ||
		BuiltStarCount != StarCount ||
		BuiltStarSeed != StarSeed ||
		!FMath::IsNearlyEqual(BuiltStarRadius, EffectiveRadius, 10.f) ||
		!FMath::IsNearlyEqual(BuiltMinElevation, MinStarElevationDegrees, 0.1f) ||
		!FMath::IsNearlyEqual(BuiltStarMinScale, StarMinScale, 0.01f) ||
		!FMath::IsNearlyEqual(BuiltStarMaxScale, StarMaxScale, 0.01f);

	if (!bNeedsRebuild)
	{
		return;
	}

	CoolStarsISM->ClearInstances();
	WhiteStarsISM->ClearInstances();
	WarmStarsISM->ClearInstances();

	FRandomStream Stream(StarSeed);
	const float MinSinZ = FMath::Sin(FMath::DegreesToRadians(FMath::Clamp(MinStarElevationDegrees, -89.f, 80.f)));
	const float RadiusScaleFactor = EffectiveRadius / 100000.f;

	for (int32 i = 0; i < StarCount; ++i)
	{
		const float SinElev = FMath::Lerp(MinSinZ, 1.f, Stream.FRand());
		const float CosElev = FMath::Sqrt(FMath::Max(0.f, 1.f - SinElev * SinElev));
		const float Azimuth = Stream.FRandRange(0.f, 2.f * PI);

		const FVector Dir(
			CosElev * FMath::Cos(Azimuth),
			CosElev * FMath::Sin(Azimuth),
			SinElev
		);

		// 대부분은 섬세한 작은 별, 약 10%는 눈에 띄는 밝은 1등성 크기로 분포
		const float SizeT = FMath::Pow(Stream.FRand(), 2.6f);
		const float StarScale = FMath::Lerp(StarMinScale, StarMaxScale, SizeT) * RadiusScaleFactor;

		// 약간의 거리 편차를 두어 깊이감 추가
		const float Dist = EffectiveRadius * Stream.FRandRange(0.92f, 1.0f);
		const FTransform InstanceTransform(FRotator::ZeroRotator, Dir * Dist, FVector(StarScale));

		const float ColorRoll = Stream.FRand();
		if (ColorRoll < 0.35f)
		{
			CoolStarsISM->AddInstance(InstanceTransform, false);
		}
		else if (ColorRoll < 0.80f)
		{
			WhiteStarsISM->AddInstance(InstanceTransform, false);
		}
		else
		{
			WarmStarsISM->AddInstance(InstanceTransform, false);
		}
	}

	CoolStarsISM->MarkRenderStateDirty();
	WhiteStarsISM->MarkRenderStateDirty();
	WarmStarsISM->MarkRenderStateDirty();

	bStarsBuilt = true;
	BuiltStarCount = StarCount;
	BuiltStarSeed = StarSeed;
	BuiltStarRadius = EffectiveRadius;
	BuiltMinElevation = MinStarElevationDegrees;
	BuiltStarMinScale = StarMinScale;
	BuiltStarMaxScale = StarMaxScale;
}

void AAltitudeSkyController::SetupCustomSpaceDome()
{
	if (!CustomSpaceDome)
	{
		return;
	}

	if (!CustomSpaceSkyMaterial)
	{
		CustomSpaceDomeMID = nullptr;
		CustomSpaceDome->SetVisibility(false);
		return;
	}

	if (!CustomSpaceDomeMID || CustomSpaceDomeMID->Parent != CustomSpaceSkyMaterial)
	{
		CustomSpaceDomeMID = UMaterialInstanceDynamic::Create(CustomSpaceSkyMaterial, this);
		CustomSpaceDome->SetMaterial(0, CustomSpaceDomeMID);
	}

	// 스카이 돔 메시의 실제 바운드 반경을 읽어 별빛 돔 살짝 바깥쪽에 정확히 맞춤
	const float DomeRadius = ComputeEffectiveStarDomeRadius() * 1.03f;
	const float MeshRadius = (SkyDomeMesh && SkyDomeMesh->GetBounds().SphereRadius > 1.f)
		? static_cast<float>(SkyDomeMesh->GetBounds().SphereRadius)
		: 500.f;
	const float UniformScale = FMath::Max(DomeRadius / MeshRadius, 1.f);
	CustomSpaceDome->SetRelativeScale3D(FVector(UniformScale));
}

FVector AAltitudeSkyController::GetTrackedCameraLocation() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return GetActorLocation();
	}

	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			return PC->PlayerCameraManager->GetCameraLocation();
		}
		if (const APawn* Pawn = PC->GetPawn())
		{
			return Pawn->GetActorLocation();
		}
	}

	return GetActorLocation();
}

float AAltitudeSkyController::ComputeTargetAlphaFromZ(float WorldZ) const
{
	const float Span = EndZ - StartZ;
	if (FMath::IsNearlyZero(Span, 1.f))
	{
		return 0.f;
	}

	const float LinearAlpha = FMath::Clamp((WorldZ - StartZ) / Span, 0.f, 1.f);
	if (AltitudeCurve)
	{
		return FMath::Clamp(AltitudeCurve->GetFloatValue(LinearAlpha), 0.f, 1.f);
	}
	return FMath::SmoothStep(0.f, 1.f, LinearAlpha);
}

void AAltitudeSkyController::ApplyAltitudeState(float Alpha, float TimeSeconds)
{
	if (!Baseline.bValid)
	{
		return;
	}

	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
	const FAltitudeSpaceLookSettings Look = GetActiveSpaceLook();

	const bool bSunsetMode = (TransitionStyle == EAltitudeSkyStyle::SunsetToSpace);

	// 노을/밤/우주 단계 계수 계산
	const float SunsetPeak = FMath::Clamp(SunsetSettings.SunsetPeakAlpha, 0.05f, 0.8f);
	const float NightStart = FMath::Clamp(FMath::Max(SunsetSettings.NightStartAlpha, SunsetPeak + 0.08f), 0.15f, 0.95f);

	float SunsetBell = 0.f;
	float NightFactor = 0.f;
	float SpaceFactor = 0.f;

	if (bSunsetMode)
	{
		if (Alpha <= SunsetPeak)
		{
			SunsetBell = FMath::SmoothStep(0.f, SunsetPeak, Alpha);
		}
		else
		{
			SunsetBell = 1.f - FMath::SmoothStep(SunsetPeak, NightStart, Alpha);
		}
		NightFactor = FMath::SmoothStep(SunsetPeak * 0.65f, NightStart, Alpha);
		SpaceFactor = FMath::SmoothStep(NightStart * 0.85f, 1.f, Alpha);
	}
	else
	{
		NightFactor = FMath::SmoothStep(0.05f, 0.85f, Alpha);
		SpaceFactor = FMath::SmoothStep(0.10f, 1.f, Alpha);
	}

	// 1. 기존 태양 DirectionalLight (Priority 2) & 내장 MoonLight (Priority 1) & EarthBounce (Priority 0)
	if (Baseline.bHasSun && DirectionalLightActor)
	{
		if (UDirectionalLightComponent* SunComp = DirectionalLightActor->FindComponentByClass<UDirectionalLightComponent>())
		{
			// 태양(2) > 달빛(1) > 하단 반사광(0) 순으로 우선순위를 분리해 Forward Shading 충돌 경고 방지
			const int32 DesiredSunPriority = FMath::Max(Baseline.SunForwardShadingPriority, 2);
			if (SunComp->ForwardShadingPriority != DesiredSunPriority)
			{
				SunComp->SetForwardShadingPriority(DesiredSunPriority);
			}

			if (bSunsetMode)
			{
				FRotator NewSunRot = Baseline.SunRotation;
				if (Alpha <= SunsetPeak)
				{
					const float T = FMath::SmoothStep(0.f, SunsetPeak, Alpha);
					NewSunRot.Pitch = FMath::Lerp(Baseline.SunRotation.Pitch, SunsetSettings.SunsetSunPitch, T);
				}
				else
				{
					const float T = FMath::SmoothStep(SunsetPeak, NightStart, Alpha);
					NewSunRot.Pitch = FMath::Lerp(SunsetSettings.SunsetSunPitch, SunsetSettings.NightSunPitch, T);
				}
				DirectionalLightActor->SetActorRotation(NewSunRot);

				const float SunFadeOut = 1.f - FMath::SmoothStep(SunsetPeak * 0.8f, NightStart, Alpha);
				const float NewIntensity = Baseline.SunIntensity * SunFadeOut;
				SunComp->SetIntensity(NewIntensity);
				SunComp->SetLightColor(FMath::Lerp(Baseline.SunColor, SunsetSettings.SunsetSunColor, SunsetBell));
				SunComp->SetVisibility(Baseline.bSunVisible && NewIntensity > 0.01f);
			}
			else
			{
				// DirectAtmosphere: 태양 각도는 유지하고 강도·색온도만 우주 톤으로 점진 전환
				DirectionalLightActor->SetActorRotation(Baseline.SunRotation);
				const float SunScale = FMath::Lerp(1.f, Look.DirectModeMinSunScale, SpaceFactor);
				SunComp->SetIntensity(Baseline.SunIntensity * SunScale);
				SunComp->SetLightColor(FMath::Lerp(Baseline.SunColor, Look.DirectModeSpaceSunColor, SpaceFactor));
				SunComp->SetVisibility(Baseline.bSunVisible);
			}
		}
	}

	if (MoonLightComponent)
	{
		MoonLightComponent->SetWorldRotation(MoonLightRotation);
		MoonLightComponent->SetCastShadows(bMoonLightCastShadows);
		if (MoonLightComponent->ForwardShadingPriority != 1)
		{
			MoonLightComponent->SetForwardShadingPriority(1);
		}

		if (bSunsetMode)
		{
			const float MoonAlpha = FMath::SmoothStep(SunsetPeak * 0.85f, NightStart + 0.08f, Alpha);
			const float MoonIntensity = Look.MoonLightIntensity * MoonAlpha;
			MoonLightComponent->SetIntensity(MoonIntensity);
			MoonLightComponent->SetLightColor(Look.MoonLightColor);
			MoonLightComponent->SetVisibility(MoonIntensity > 0.01f);
		}
		else
		{
			MoonLightComponent->SetIntensity(0.f);
			MoonLightComponent->SetVisibility(false);
		}
	}

	if (EarthBounceLightComponent)
	{
		EarthBounceLightComponent->SetWorldRotation(EarthBounceRotation);
		if (EarthBounceLightComponent->ForwardShadingPriority != 0)
		{
			EarthBounceLightComponent->SetForwardShadingPriority(0);
		}

		const float BounceAlpha = bSunsetMode
			? FMath::SmoothStep(SunsetPeak * 0.85f, NightStart + 0.08f, Alpha)
			: SpaceFactor;
		const float BounceIntensity = Look.EarthBounceIntensity * BounceAlpha;
		EarthBounceLightComponent->SetIntensity(BounceIntensity);
		EarthBounceLightComponent->SetLightColor(Look.EarthBounceColor);
		EarthBounceLightComponent->SetVisibility(BounceIntensity > 0.01f);
	}

	// 2. SkyAtmosphere (대기 산란 & 우주 암전 + 지평선 하반구 GroundAlbedo 암전)
	if (Baseline.bHasAtmosphere && SkyAtmosphereActor)
	{
		if (USkyAtmosphereComponent* AtmoComp = SkyAtmosphereActor->GetComponent())
		{
			if (!Baseline.bHasGroundAlbedo)
			{
				Baseline.GroundAlbedo = AtmoComp->GroundAlbedo;
				Baseline.bHasGroundAlbedo = true;
			}

			const float AtmoFade = bSunsetMode
				? FMath::SmoothStep(SunsetPeak * 0.5f, 1.f, Alpha)
				: FMath::SmoothStep(0.05f, 0.95f, Alpha);

			const float NewRayleigh = Baseline.RayleighScatteringScale * FMath::Lerp(1.f, Look.SpaceRayleighScaleRatio, AtmoFade);
			const float NewMie = Baseline.MieScatteringScale * FMath::Lerp(1.f, Look.SpaceMieScaleRatio, AtmoFade);
			const FLinearColor NewLuminance = FMath::Lerp(Baseline.SkyLuminanceFactor, Look.SpaceSkyLuminanceFactor, AtmoFade);

			// 밤 구간에 접어들 때 지평선 아래 가상 지표면(GroundAlbedo)이 밝은 띠로 남지 않도록 하늘 암전과 보조를 맞춰 어둡게 보간
			const float GroundFade = FMath::Max(NightFactor, AtmoFade);
			const FColor NewGroundAlbedo = (GroundFade <= KINDA_SMALL_NUMBER)
				? Baseline.GroundAlbedo
				: FMath::Lerp(FLinearColor::FromSRGBColor(Baseline.GroundAlbedo), Look.SpaceGroundAlbedo, GroundFade).ToFColor(true);

			AtmoComp->SetRayleighScatteringScale(NewRayleigh);
			AtmoComp->SetMieScatteringScale(NewMie);
			AtmoComp->SetSkyLuminanceFactor(NewLuminance);
			AtmoComp->SetGroundAlbedo(NewGroundAlbedo);
		}
	}

	// 3. SkyLight (환경광)
	if (Baseline.bHasSkyLight && SkyLightActor)
	{
		if (USkyLightComponent* SkyLightComp = SkyLightActor->GetLightComponent())
		{
			const float SkyLightT = bSunsetMode ? NightFactor : SpaceFactor;
			const float NewIntensity = FMath::Lerp(Baseline.SkyLightIntensity, Look.SpaceSkyLightIntensity, SkyLightT);
			const FLinearColor SunsetTint = FMath::Lerp(Baseline.SkyLightColor, SunsetSettings.SunsetSunColor, SunsetBell * 0.35f);
			const FLinearColor NewColor = FMath::Lerp(SunsetTint, Look.SpaceSkyLightColor, SkyLightT);
			const FLinearColor NewLowerHemi = FMath::Lerp(Baseline.LowerHemisphereColor, Look.SpaceLowerHemisphereColor, SkyLightT);

			SkyLightComp->SetIntensity(NewIntensity);
			SkyLightComp->SetLightColor(NewColor);
			SkyLightComp->SetLowerHemisphereColor(NewLowerHemi);

			if (!SkyLightComp->bRealTimeCapture && FMath::Abs(Alpha - LastSkyLightRecaptureAlpha) >= 0.08f)
			{
				LastSkyLightRecaptureAlpha = Alpha;
				SkyLightComp->RecaptureSky();
			}
		}
	}

	// 4. ExponentialHeightFog (안개)
	if (Baseline.bHasFog && HeightFogActor)
	{
		if (UExponentialHeightFogComponent* FogComp = HeightFogActor->GetComponent())
		{
			const float FogFade = bSunsetMode
				? FMath::SmoothStep(SunsetPeak * 0.6f, 0.92f, Alpha)
				: FMath::SmoothStep(0.08f, 0.88f, Alpha);

			const float DensityScale = FMath::Lerp(1.f, Look.SpaceFogDensityRatio, FogFade);
			FogComp->SetFogDensity(Baseline.FogDensity * DensityScale);
			FogComp->SetSecondFogDensity(Baseline.SecondFogDensity * DensityScale);
			FogComp->SetFogMaxOpacity(Baseline.FogMaxOpacity * FMath::Lerp(1.f, Look.SpaceFogMaxOpacityRatio, FogFade));

			const FLinearColor BaseToSunset = FMath::Lerp(Baseline.FogInscatteringColor, SunsetSettings.SunsetFogColor, SunsetBell);
			const FLinearColor NewFogColor = FMath::Lerp(BaseToSunset, Look.SpaceFogColor, FogFade);
			FogComp->SetFogInscatteringColor(NewFogColor);
			FogComp->SetDirectionalInscatteringColor(FMath::Lerp(Baseline.FogDirectionalInscatteringColor, Look.SpaceFogColor, FogFade));
		}
	}

	// 5. VolumetricCloud (고고도 구름 페이드아웃)
	if (bFadeOutCloudsInSpace && Baseline.bHasCloud && VolumetricCloudActor)
	{
		if (UVolumetricCloudComponent* CloudComp = VolumetricCloudActor->FindComponentByClass<UVolumetricCloudComponent>())
		{
			const float FadeEnd = FMath::Max(CloudHideAlpha, CloudFadeStartAlpha + 0.02f);
			const float CloudFade = FMath::SmoothStep(CloudFadeStartAlpha, FadeEnd, Alpha);
			const bool bShouldShow = Baseline.bCloudVisible && (Alpha < FadeEnd);

			CloudComp->SetVisibility(bShouldShow);
			if (bShouldShow)
			{
				const float NewLayerHeight = FMath::Max(0.05f, Baseline.CloudLayerHeight * (1.f - CloudFade * 0.92f));
				CloudComp->SetLayerHeight(NewLayerHeight);
			}
		}
	}

	// 6. PostProcess (자동 노출 억제 & 블룸)
	if (PostProcessComponent)
	{
		const float PPWeight = bEnablePostProcessOverride
			? FMath::SmoothStep(0.15f, 0.95f, Alpha)
			: 0.f;

		PostProcessComponent->bEnabled = (PPWeight > 0.001f);
		PostProcessComponent->BlendWeight = PPWeight;

		if (PostProcessComponent->bEnabled)
		{
			FPostProcessSettings& PP = PostProcessComponent->Settings;
			PP.bOverride_AutoExposureBias = true;
			PP.AutoExposureBias = Look.SpaceExposureBias;

			PP.bOverride_AutoExposureMinBrightness = true;
			PP.AutoExposureMinBrightness = Look.SpaceAutoExposureMinEV100;

			PP.bOverride_BloomIntensity = true;
			PP.BloomIntensity = Look.SpaceBloomIntensity;
		}
	}

	// 7. 별빛 돔 & 선택적 커스텀 우주 스카이돔
	const float StarFull = FMath::Max(StarFullAlpha, StarAppearStartAlpha + 0.05f);
	const float StarAlpha = FMath::SmoothStep(StarAppearStartAlpha, StarFull, Alpha);
	UpdateStarMaterials(StarAlpha, Look.StarBrightnessMultiplier, TimeSeconds);
}

void AAltitudeSkyController::UpdateStarMaterials(float StarAlpha, float StarBrightnessMul, float TimeSeconds)
{
	const bool bShowStars = bEnableProceduralStars && (StarAlpha > 0.005f) && (StarCount > 0);

	if (CoolStarsISM)
	{
		CoolStarsISM->SetVisibility(bShowStars);
	}
	if (WhiteStarsISM)
	{
		WhiteStarsISM->SetVisibility(bShowStars);
	}
	if (WarmStarsISM)
	{
		WarmStarsISM->SetVisibility(bShowStars);
	}

	if (bShowStars)
	{
		const float TwinkleAmp = FMath::Clamp(StarTwinkleAmount, 0.f, 0.8f);
		const float Phase = TimeSeconds * StarTwinkleSpeed;

		const float CoolTwinkle = 1.f + TwinkleAmp * FMath::Sin(Phase * 1.15f);
		const float WhiteTwinkle = 1.f + TwinkleAmp * FMath::Sin(Phase * 0.87f + 2.1f);
		const float WarmTwinkle = 1.f + TwinkleAmp * FMath::Sin(Phase * 1.42f + 4.3f);

		const float IntensityBase = StarBaseIntensity * StarBrightnessMul * StarAlpha;

		if (CoolStarsMID)
		{
			CoolStarsMID->SetScalarParameterValue(TEXT("Fade"), StarAlpha);
			CoolStarsMID->SetScalarParameterValue(TEXT("Intensity"), IntensityBase * 1.15f * CoolTwinkle);
		}
		if (WhiteStarsMID)
		{
			WhiteStarsMID->SetScalarParameterValue(TEXT("Fade"), StarAlpha);
			WhiteStarsMID->SetScalarParameterValue(TEXT("Intensity"), IntensityBase * WhiteTwinkle);
		}
		if (WarmStarsMID)
		{
			WarmStarsMID->SetScalarParameterValue(TEXT("Fade"), StarAlpha);
			WarmStarsMID->SetScalarParameterValue(TEXT("Intensity"), IntensityBase * 0.95f * WarmTwinkle);
		}
	}

	if (CustomSpaceDome)
	{
		const bool bShowCustomDome = (CustomSpaceDomeMID != nullptr) && (StarAlpha > 0.005f);
		CustomSpaceDome->SetVisibility(bShowCustomDome);
		if (bShowCustomDome && CustomSpaceDomeMID)
		{
			CustomSpaceDomeMID->SetScalarParameterValue(CustomSpaceAlphaParamName, StarAlpha);
		}
	}
}
