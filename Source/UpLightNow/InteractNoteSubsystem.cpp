// InteractNoteSubsystem.cpp

#include "InteractNoteSubsystem.h"

#include "InteractNoteComponent.h"
#include "InteractableComponent.h"
#include "ReflectBoostComponent.h"
#include "Components/InputComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace InteractNoteUI
{
	// 한글 문구 (소스 인코딩 영향을 받지 않도록 유니코드 이스케이프로 작성)
	// 반사 강화 알림
	static const TCHAR* BoostToastText = TEXT("\uBC18\uC0AC \uAC15\uD654! \uB2E4\uC74C \uBE5B \uBC1C\uC0AC\uB294 \uAC70\uC6B8\uC5D0\uC11C \uACC4\uC18D \uD295\uACA8 \uB098\uAC11\uB2C8\uB2E4");
	// "[F] 닫기"
	static const TCHAR* CloseText = TEXT("[F]  \uB2EB\uAE30");

	static constexpr float PreviewSize = 320.f;
	static constexpr float PreviewRadius = 100.f;   // 미니어처를 이 반지름으로 맞춰서 찍음
	static constexpr float StudioHeight = 50000.f;   // 플레이어 위쪽 이 높이에 촬영용 액터를 띄움
}

bool UInteractNoteSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UInteractNoteSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UInteractNoteSubsystem, STATGROUP_Tickables);
}

void UInteractNoteSubsystem::RegisterInteractable(UInteractableComponent* Interactable)
{
	if (Interactable)
	{
		Interactables.AddUnique(Interactable);
	}
}

void UInteractNoteSubsystem::UnregisterInteractable(UInteractableComponent* Interactable)
{
	Interactables.Remove(Interactable);
	if (Interactable && OpenedNote.Get() == Interactable)
	{
		CloseNote();
	}
}

void UInteractNoteSubsystem::Deinitialize()
{
	RemoveWidgets();
	if (IsValid(PreviewActor))
	{
		PreviewActor->Destroy();
	}
	PreviewActor = nullptr;
	Super::Deinitialize();
}

void UInteractNoteSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->GetPawn())
	{
		return;
	}

	EnsureWidgets();

	// 잠깐 떴다 사라지는 알림
	if (ToastTimeLeft > 0.f)
	{
		ToastTimeLeft -= DeltaTime;
		if (ToastTimeLeft <= 0.f && ToastWidget.IsValid())
		{
			ToastWidget->SetVisibility(EVisibility::Collapsed);
		}
	}

	if (bOpen)
	{
		UpdatePreview(DeltaTime);
		if (!OpenedNote.IsValid() || PC->WasInputKeyJustPressed(EKeys::F) || PC->WasInputKeyJustPressed(EKeys::Escape))
		{
			CloseNote();
		}
		return;
	}

	UInteractableComponent* Target = FindTarget(PC);
	if (PromptWidget.IsValid())
	{
		PromptWidget->SetVisibility(Target ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
	if (Target && PromptText.IsValid())
	{
		PromptText->SetText(Target->GetPromptText());
	}

	if (Target && PC->WasInputKeyJustPressed(EKeys::F))
	{
		if (UInteractNoteComponent* Note = Cast<UInteractNoteComponent>(Target))
		{
			OpenNote(PC, Note);
		}
		else if (UReflectBoostComponent* Boost = Cast<UReflectBoostComponent>(Target))
		{
			if (Boost->Apply(PC))
			{
				ShowToast(FText::FromString(InteractNoteUI::BoostToastText), 2.5f);
			}
		}
	}
}

void UInteractNoteSubsystem::ShowToast(const FText& Message, float Duration)
{
	if (ToastText.IsValid())
	{
		ToastText->SetText(Message);
	}
	if (ToastWidget.IsValid())
	{
		ToastWidget->SetVisibility(EVisibility::HitTestInvisible);
	}
	ToastTimeLeft = Duration;
}

UInteractableComponent* UInteractNoteSubsystem::FindTarget(APlayerController* PC) const
{
	const APawn* Pawn = PC->GetPawn();
	const FVector PawnLoc = Pawn->GetActorLocation();

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector CamFwd = CamRot.Vector();

	UInteractableComponent* Best = nullptr;
	float BestDist = TNumericLimits<float>::Max();

	for (const TWeakObjectPtr<UInteractableComponent>& Weak : Interactables)
	{
		UInteractableComponent* Note = Weak.Get();
		if (!Note || !Note->GetOwner() || Note->GetOwner()->IsHidden())
		{
			continue;
		}

		const float Dist = Note->GetDistanceTo(PawnLoc);
		if (Dist > Note->InteractDistance)
		{
			continue;
		}

		// 대략 카메라가 바라보는 쪽에 있을 때만 (등 뒤에 있는 것은 제외)
		const FVector ToNote = (Note->GetCenter() - CamLoc).GetSafeNormal();
		if (Dist > 30.f && FVector::DotProduct(ToNote, CamFwd) < 0.25f)
		{
			continue;
		}

		if (Dist < BestDist)
		{
			BestDist = Dist;
			Best = Note;
		}
	}
	return Best;
}

void UInteractNoteSubsystem::OpenNote(APlayerController* PC, UInteractNoteComponent* Note)
{
	if (!PC || !Note || bOpen)
	{
		return;
	}
	bOpen = true;
	OpenedNote = Note;
	OpenedPC = PC;

	if (Note->PopupOpenSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Note->PopupOpenSound, Note->GetCenter());
	}
	Note->OnNoteOpened.Broadcast(Note);

	if (TitleText.IsValid())
	{
		TitleText->SetText(Note->GetDisplayTitle());
	}
	if (BodyText.IsValid())
	{
		BodyText->SetText(Note->Body);
	}

	// 미니어처 준비
	UStaticMesh* Mesh = Note->bShowPreview ? Note->GetPreviewMesh() : nullptr;
	if (Mesh)
	{
		EnsurePreviewStudio(PC->GetPawn()->GetActorLocation());
		PreviewMeshComp->SetStaticMesh(Mesh);
		PreviewMeshComp->SetVisibility(true);
		PreviewSpeed = Note->PreviewRotateSpeed;
		PreviewYaw = 0.f;
		PreviewCapture->bCaptureEveryFrame = true;
		UpdatePreview(0.f);
	}
	if (PreviewBox.IsValid())
	{
		PreviewBox->SetVisibility(Mesh ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}

	if (PromptWidget.IsValid())
	{
		PromptWidget->SetVisibility(EVisibility::Collapsed);
	}
	if (PanelWidget.IsValid())
	{
		PanelWidget->SetVisibility(EVisibility::HitTestInvisible);
	}

	// 열려 있는 동안 이동/시점/빛 발사 등 다른 입력 막기
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	if (!BlockInput)
	{
		BlockInput = NewObject<UInputComponent>(this, TEXT("InteractNoteBlockInput"));
		BlockInput->bBlockInput = true;
		BlockInput->Priority = 1000;
	}
	PC->PushInputComponent(BlockInput);
}

void UInteractNoteSubsystem::CloseNote()
{
	if (!bOpen)
	{
		return;
	}
	bOpen = false;

	if (PanelWidget.IsValid())
	{
		PanelWidget->SetVisibility(EVisibility::Collapsed);
	}
	if (PreviewCapture)
	{
		PreviewCapture->bCaptureEveryFrame = false;
	}
	if (PreviewMeshComp)
	{
		PreviewMeshComp->SetVisibility(false);
	}

	if (APlayerController* PC = OpenedPC.Get())
	{
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
		if (BlockInput)
		{
			PC->PopInputComponent(BlockInput);
		}
	}
	UInteractNoteComponent* ClosedNote = OpenedNote.Get();
	OpenedNote.Reset();
	OpenedPC.Reset();

	if (ClosedNote)
	{
		if (ClosedNote->PopupCloseSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, ClosedNote->PopupCloseSound, ClosedNote->GetCenter());
		}
		ClosedNote->OnNoteClosed.Broadcast(ClosedNote);

		// 닫은 뒤 다른 레벨로 (엔딩씬 등)
		if (ClosedNote->bOpenLevelAfterClose && !ClosedNote->LevelToOpen.IsNull())
		{
			const TSoftObjectPtr<UWorld> Level = ClosedNote->LevelToOpen;
			TWeakObjectPtr<UWorld> WeakWorld = GetWorld();
			auto OpenIt = [WeakWorld, Level]()
			{
				if (UWorld* World = WeakWorld.Get())
				{
					UGameplayStatics::OpenLevelBySoftObjectPtr(World, Level);
				}
			};
			if (ClosedNote->OpenLevelDelay > KINDA_SMALL_NUMBER && GetWorld())
			{
				FTimerHandle Handle;
				GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(OpenIt), ClosedNote->OpenLevelDelay, false);
			}
			else
			{
				OpenIt();
			}
		}
	}
}

void UInteractNoteSubsystem::EnsurePreviewStudio(const FVector& NearLocation)
{
	if (IsValid(PreviewActor))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	StudioCenter = NearLocation + FVector(0.f, 0.f, InteractNoteUI::StudioHeight);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	PreviewActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(StudioCenter), Params);

	USceneComponent* Root = NewObject<USceneComponent>(PreviewActor, TEXT("Root"));
	PreviewActor->SetRootComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(StudioCenter);

	PreviewMeshComp = NewObject<UStaticMeshComponent>(PreviewActor, TEXT("PreviewMesh"));
	PreviewMeshComp->SetMobility(EComponentMobility::Movable);
	PreviewMeshComp->SetupAttachment(Root);
	PreviewMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PreviewMeshComp->SetCastShadow(false);
	PreviewMeshComp->SetVisibleInSceneCaptureOnly(true);
	PreviewMeshComp->RegisterComponent();

	PreviewLight = NewObject<UPointLightComponent>(PreviewActor, TEXT("PreviewLight"));
	PreviewLight->SetupAttachment(Root);
	PreviewLight->SetIntensity(20000.f);
	PreviewLight->SetAttenuationRadius(2000.f);
	PreviewLight->SetCastShadows(false);
	PreviewLight->RegisterComponent();
	PreviewLight->SetWorldLocation(StudioCenter + FVector(-300.f, 200.f, 250.f));

	PreviewTarget = NewObject<UTextureRenderTarget2D>(this, TEXT("InteractNotePreviewRT"));
	PreviewTarget->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
	PreviewTarget->ClearColor = FLinearColor(0.02f, 0.02f, 0.03f, 1.f);
	PreviewTarget->InitAutoFormat(512, 512);
	PreviewTarget->UpdateResourceImmediate(true);

	PreviewCapture = NewObject<USceneCaptureComponent2D>(PreviewActor, TEXT("PreviewCapture"));
	PreviewCapture->SetupAttachment(Root);
	PreviewCapture->bCaptureEveryFrame = false;
	PreviewCapture->bCaptureOnMovement = false;
	PreviewCapture->FOVAngle = 30.f;
	PreviewCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	PreviewCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	PreviewCapture->TextureTarget = PreviewTarget;
	PreviewCapture->ShowFlags.SetFog(false);
	PreviewCapture->ShowFlags.SetAtmosphere(false);
	PreviewCapture->RegisterComponent();
	PreviewCapture->ShowOnlyComponent(PreviewMeshComp);

	const FVector CamPos = StudioCenter + FVector(-400.f, 0.f, 140.f);
	PreviewCapture->SetWorldLocationAndRotation(CamPos, (StudioCenter - CamPos).Rotation());

	PreviewBrush.SetResourceObject(PreviewTarget);
	PreviewBrush.ImageSize = FVector2D(InteractNoteUI::PreviewSize, InteractNoteUI::PreviewSize);
	PreviewBrush.DrawAs = ESlateBrushDrawType::Image;
}

void UInteractNoteSubsystem::UpdatePreview(float DeltaTime)
{
	if (!PreviewMeshComp || !PreviewMeshComp->IsVisible())
	{
		return;
	}
	const UStaticMesh* Mesh = PreviewMeshComp->GetStaticMesh();
	if (!Mesh)
	{
		return;
	}

	PreviewYaw = FMath::Fmod(PreviewYaw + PreviewSpeed * DeltaTime, 360.f);

	// 메시 크기와 상관없이 같은 크기로 보이도록 맞추고, 바운딩 중심을 기준으로 회전
	const FBoxSphereBounds Bounds = Mesh->GetBounds();
	const float Scale = InteractNoteUI::PreviewRadius / FMath::Max(Bounds.SphereRadius, 1.f);
	const FRotator Rot(0.f, PreviewYaw, 0.f);
	PreviewMeshComp->SetWorldScale3D(FVector(Scale));
	PreviewMeshComp->SetWorldLocationAndRotation(StudioCenter - Rot.RotateVector(Bounds.Origin * Scale), Rot);
}

void UInteractNoteSubsystem::EnsureWidgets()
{
	if (bWidgetsAdded)
	{
		return;
	}
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");

	// 다가갔을 때 화면 아래쪽에 뜨는 안내
	PromptWidget =
		SNew(SOverlay)
		.Visibility(EVisibility::Collapsed)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 0.f, 140.f))
		[
			SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.6f))
			.Padding(FMargin(20.f, 8.f))
			[
				SAssignNew(PromptText, STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
				.ColorAndOpacity(FLinearColor::White)
			]
		];

	// 화면 위쪽에 잠깐 뜨는 알림 (반사 강화 등)
	ToastWidget =
		SNew(SOverlay)
		.Visibility(EVisibility::Collapsed)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 120.f, 0.f, 0.f))
		[
			SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.6f))
			.Padding(FMargin(24.f, 10.f))
			[
				SAssignNew(ToastText, STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
				.ColorAndOpacity(FLinearColor(1.f, 0.85f, 0.35f))
			]
		];

	// 글 창
	PanelWidget =
		SNew(SOverlay)
		.Visibility(EVisibility::Collapsed)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(760.f)
			.MaxDesiredHeight(880.f)
			[
				SNew(SBorder)
				.BorderImage(White)
				.BorderBackgroundColor(FLinearColor(0.03f, 0.03f, 0.05f, 0.92f))
				.Padding(FMargin(36.f, 28.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						SAssignNew(PreviewBox, SBox)
						.WidthOverride(InteractNoteUI::PreviewSize)
						.HeightOverride(InteractNoteUI::PreviewSize)
						[
							SNew(SImage)
							.Image(&PreviewBrush)
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(FMargin(0.f, 16.f, 0.f, 12.f))
					[
						SAssignNew(TitleText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 28))
						.ColorAndOpacity(FLinearColor(1.f, 0.85f, 0.45f))
						.Justification(ETextJustify::Center)
					]
					+ SVerticalBox::Slot()
					.FillHeight(1.f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(BodyText, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 18))
							.ColorAndOpacity(FLinearColor(0.9f, 0.9f, 0.9f))
							.AutoWrapText(true)
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Right)
					.Padding(FMargin(0.f, 14.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(InteractNoteUI::CloseText))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
						.ColorAndOpacity(FLinearColor(0.7f, 0.7f, 0.7f))
					]
				]
			]
		];

	Viewport->AddViewportWidgetContent(PromptWidget.ToSharedRef(), 40);
	Viewport->AddViewportWidgetContent(PanelWidget.ToSharedRef(), 41);
	Viewport->AddViewportWidgetContent(ToastWidget.ToSharedRef(), 42);
	bWidgetsAdded = true;
}

void UInteractNoteSubsystem::RemoveWidgets()
{
	if (!bWidgetsAdded)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		if (PromptWidget.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(PromptWidget.ToSharedRef());
		}
		if (PanelWidget.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(PanelWidget.ToSharedRef());
		}
		if (ToastWidget.IsValid())
		{
			Viewport->RemoveViewportWidgetContent(ToastWidget.ToSharedRef());
		}
	}
	PromptWidget.Reset();
	PromptText.Reset();
	ToastWidget.Reset();
	ToastText.Reset();
	PanelWidget.Reset();
	TitleText.Reset();
	BodyText.Reset();
	PreviewBox.Reset();
	bWidgetsAdded = false;
}
