// RunEndingSubsystem.cpp

#include "RunEndingSubsystem.h"

#include "EndingComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

const TCHAR* URunEndingSubsystem::SaveSlotName = TEXT("RunRecords");

namespace RunEndingUI
{
	static const TCHAR* EnterHint = TEXT("[Enter]  \uD655\uC778");
	static const TCHAR* ContinueLabel = TEXT("\uACC4\uC18D");
	static const TCHAR* LeaderboardTitle = TEXT("\uC5ED\uB300 \uAE30\uB85D");
	static const FLinearColor Gold(1.f, 0.88f, 0.62f, 1.f);
	static const FLinearColor Soft(0.85f, 0.85f, 0.85f, 1.f);
}

// 레벨 시작 후 첫 조작을 감지 (입력은 그대로 통과시킴)
class FRunFirstInputProcessor : public IInputProcessor
{
public:
	explicit FRunFirstInputProcessor(TFunction<void()> InCallback) : Callback(MoveTemp(InCallback)) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		Fire();
		return false;
	}
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		Fire();
		return false;
	}
	virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override
	{
		if (FMath::Abs(InAnalogInputEvent.GetAnalogValue()) > 0.3f)
		{
			Fire();
		}
		return false;
	}
	virtual const TCHAR* GetDebugName() const override { return TEXT("RunFirstInput"); }

private:
	void Fire()
	{
		if (Callback)
		{
			Callback();
		}
	}
	TFunction<void()> Callback;
};

// 크레딧 중 Esc로 건너뛰기 / 마우스 버튼을 누르고 있으면 빠르게
class FRunCreditsSkipProcessor : public IInputProcessor
{
public:
	FRunCreditsSkipProcessor(TFunction<void()> InCallback, TFunction<void(bool)> InHoldCallback)
		: Callback(MoveTemp(InCallback)), HoldCallback(MoveTemp(InHoldCallback)) {}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		if (HoldCallback)
		{
			HoldCallback(true);
		}
		return true;
	}
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		if (HoldCallback)
		{
			HoldCallback(false);
		}
		return true;
	}
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		if (HoldCallback)
		{
			HoldCallback(true);
		}
		return true;
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		if (InKeyEvent.GetKey() == EKeys::Escape && Callback)
		{
			Callback();
			return true;
		}
		return false;
	}
	virtual const TCHAR* GetDebugName() const override { return TEXT("RunCreditsSkip"); }

private:
	TFunction<void()> Callback;
	TFunction<void(bool)> HoldCallback;
};

bool URunEndingSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId URunEndingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URunEndingSubsystem, STATGROUP_Tickables);
}

bool URunEndingSubsystem::IsEndingActiveIn(const UWorld* World)
{
	const URunEndingSubsystem* Sub = World ? World->GetSubsystem<URunEndingSubsystem>() : nullptr;
	return Sub && Sub->IsEndingActive();
}

void URunEndingSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (FSlateApplication::IsInitialized() && !InputProcessor.IsValid())
	{
		TWeakObjectPtr<URunEndingSubsystem> WeakThis(this);
		InputProcessor = MakeShared<FRunFirstInputProcessor>([WeakThis]()
		{
			if (URunEndingSubsystem* Self = WeakThis.Get())
			{
				Self->OnFirstInput();
			}
		});
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	}
}

void URunEndingSubsystem::Deinitialize()
{
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	if (SkipProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(SkipProcessor);
	}
	SkipProcessor.Reset();
	RemoveOverlay();
	Super::Deinitialize();
}

void URunEndingSubsystem::ArmTimer()
{
	bArmed = true;
}

void URunEndingSubsystem::OnFirstInput()
{
	if (bArmed && !bTimerStarted)
	{
		bTimerStarted = true;
		StartTime = FPlatformTime::Seconds();
	}
	// 시작한 뒤에는 더 감지할 필요 없음
	if (bTimerStarted && InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		// 입력 처리 도중에는 해제하지 않고 다음 Tick에서 해제
	}
}

void URunEndingSubsystem::StopTimer()
{
	if (bTimerStopped)
	{
		return;
	}
	if (!bTimerStarted)
	{
		// 조작 없이 끝난 경우(거의 없음): 0초가 아니라 지금부터 0으로 기록
		bTimerStarted = true;
		StartTime = FPlatformTime::Seconds();
	}
	FinalSeconds = static_cast<float>(FPlatformTime::Seconds() - StartTime);
	bTimerStopped = true;
}

float URunEndingSubsystem::GetElapsedSeconds() const
{
	if (bTimerStopped)
	{
		return FinalSeconds;
	}
	return bTimerStarted ? static_cast<float>(FPlatformTime::Seconds() - StartTime) : 0.f;
}

FString URunEndingSubsystem::FormatTime(float Seconds)
{
	const int32 TotalCs = FMath::Max(0, FMath::FloorToInt(Seconds * 100.f));
	const int32 Cs = TotalCs % 100;
	const int32 TotalS = TotalCs / 100;
	const int32 S = TotalS % 60;
	const int32 M = (TotalS / 60) % 60;
	const int32 H = TotalS / 3600;
	if (H > 0)
	{
		return FString::Printf(TEXT("%d:%02d:%02d.%02d"), H, M, S, Cs);
	}
	return FString::Printf(TEXT("%02d:%02d.%02d"), M, S, Cs);
}

void URunEndingSubsystem::PlayUISound(USoundBase* Sound) const
{
	if (Sound)
	{
		UGameplayStatics::PlaySound2D(GetWorld(), Sound);
	}
}

// ---------------------------------------------------------------- 엔딩 흐름

void URunEndingSubsystem::BeginEnding(UEndingComponent* InSettings)
{
	if (!InSettings || Stage != EStage::None)
	{
		return;
	}
	StopTimer();
	Settings = InSettings;
	Stage = EStage::NameInput;
	BackdropAlpha = 0.f;
	FarewellTextAlpha = 0.f;

	EnsureOverlay();

	const int32 MaxLen = InSettings->MaxNameLength;
	SAssignNew(NameBox, SEditableTextBox)
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 24))
		.Justification(ETextJustify::Center)
		.OnTextChanged_Lambda([this, MaxLen](const FText& NewText)
		{
			const FString S = NewText.ToString();
			if (S.Len() > MaxLen && NameBox.IsValid())
			{
				NameBox->SetText(FText::FromString(S.Left(MaxLen)));
			}
		})
		.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type CommitType)
		{
			if (CommitType == ETextCommit::OnEnter)
			{
				SubmitName(Text.ToString());
			}
		});

	SetPanelContent(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 28.f)
		[
			SNew(STextBlock)
			.Text(InSettings->NameQuestion)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 32))
			.ColorAndOpacity(RunEndingUI::Gold)
			.ShadowOffset(FVector2D(2.f, 2.f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f))
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SBox).WidthOverride(460.f)
			[
				NameBox.ToSharedRef()
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 18.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(RunEndingUI::EnterHint))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
			.ColorAndOpacity(RunEndingUI::Soft)
		]);

	// 게임 입력을 끄고 UI로
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		PC->bShowMouseCursor = true;
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(NameBox);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
	FocusWidget(NameBox);
}

void URunEndingSubsystem::SubmitName(const FString& InName)
{
	if (Stage != EStage::NameInput)
	{
		return;
	}
	UEndingComponent* S = Settings.Get();
	PlayerName = InName.TrimStartAndEnd();
	if (PlayerName.IsEmpty())
	{
		PlayerName = S ? S->DefaultName : FString(TEXT("?"));
	}
	PlayUISound(S ? S->ConfirmSound.Get() : nullptr);
	ShowRecord();
}

TArray<FRunRecord> URunEndingSubsystem::SaveRecord(const FRunRecord& Record, int32& OutIndex) const
{
	URunRecordSave* Save = Cast<URunRecordSave>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0));
	if (!Save)
	{
		Save = Cast<URunRecordSave>(UGameplayStatics::CreateSaveGameObject(URunRecordSave::StaticClass()));
	}
	TArray<FRunRecord> Sorted;
	if (Save)
	{
		Save->Records.Add(Record);
		UGameplayStatics::SaveGameToSlot(Save, SaveSlotName, 0);
		Sorted = Save->Records;
	}
	else
	{
		Sorted.Add(Record);
	}
	Sorted.StableSort([](const FRunRecord& A, const FRunRecord& B) { return A.Seconds < B.Seconds; });
	OutIndex = Sorted.IndexOfByPredicate([&Record](const FRunRecord& R)
	{
		return R.Date == Record.Date && R.Name == Record.Name && R.Seconds == Record.Seconds;
	});
	return Sorted;
}

void URunEndingSubsystem::ShowRecord()
{
	Stage = EStage::Record;
	UEndingComponent* S = Settings.Get();

	FRunRecord Record;
	Record.Name = PlayerName;
	Record.Seconds = FinalSeconds;
	Record.Date = FDateTime::Now();
	int32 MyIndex = INDEX_NONE;
	const TArray<FRunRecord> Sorted = SaveRecord(Record, MyIndex);
	if (S)
	{
		S->OnRunRecorded.Broadcast(PlayerName, FinalSeconds);
	}

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 18.f)
	[
		SNew(STextBlock)
		.Text(S ? S->RecordTitle : FText::GetEmpty())
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 18))
		.ColorAndOpacity(RunEndingUI::Soft)
	];
	Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 30.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(FString::Printf(TEXT("%s  :  %s"), *PlayerName, *FormatTime(FinalSeconds))))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 40))
		.ColorAndOpacity(RunEndingUI::Gold)
		.ShadowOffset(FVector2D(2.f, 2.f))
		.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f))
	];

	const int32 Count = S ? FMath::Min(S->LeaderboardCount, Sorted.Num()) : 0;
	if (Count > 0)
	{
		Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(RunEndingUI::LeaderboardTitle))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
			.ColorAndOpacity(RunEndingUI::Soft)
		];
		for (int32 i = 0; i < Count; ++i)
		{
			const bool bMine = (i == MyIndex);
			Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%d.  %s  :  %s"), i + 1, *Sorted[i].Name, *FormatTime(Sorted[i].Seconds))))
				.Font(FCoreStyle::GetDefaultFontStyle(bMine ? "Bold" : "Regular", 16))
				.ColorAndOpacity(bMine ? RunEndingUI::Gold : RunEndingUI::Soft)
			];
		}
		if (MyIndex >= Count)
		{
			Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%d.  %s  :  %s"), MyIndex + 1, *PlayerName, *FormatTime(FinalSeconds))))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
				.ColorAndOpacity(RunEndingUI::Gold)
			];
		}
	}

	SAssignNew(ContinueButton, SButton)
		.HAlign(HAlign_Center)
		.ContentPadding(FMargin(36.f, 8.f))
		.OnClicked_Lambda([this]()
		{
			if (Stage == EStage::Record)
			{
				UEndingComponent* Cur = Settings.Get();
				PlayUISound(Cur ? Cur->ConfirmSound.Get() : nullptr);
				StartFarewell();
			}
			return FReply::Handled();
		})
		[
			SNew(STextBlock)
			.Text(FText::FromString(RunEndingUI::ContinueLabel))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
		];

	Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 32.f, 0.f, 0.f)
	[
		ContinueButton.ToSharedRef()
	];
	Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(TEXT("[Enter]")))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
		.ColorAndOpacity(RunEndingUI::Soft)
	];

	SetPanelContent(Box);
	NameBox.Reset();

	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(ContinueButton);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
	FocusWidget(ContinueButton);
}

void URunEndingSubsystem::StartFarewell()
{
	Stage = EStage::Farewell;
	FarewellElapsed = 0.f;
	UEndingComponent* S = Settings.Get();
	FarewellLine = S ? S->FarewellText : FText::GetEmpty();
	SetPanelContent(SNew(SBox));
	ContinueButton.Reset();
	PlayUISound(S ? S->FarewellSound.Get() : nullptr);

	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		PC->bShowMouseCursor = false;
	}
}

void URunEndingSubsystem::FinishEnding()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	UEndingComponent* S = Settings.Get();
	if (SkipProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(SkipProcessor);
	}
	SkipProcessor.Reset();
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
	}
	Stage = EStage::None;

	if (S && !S->ReturnLevel.IsNull())
	{
		UGameplayStatics::OpenLevelBySoftObjectPtr(World, S->ReturnLevel);
	}
	else
	{
		// 시작 화면이 아직 없으면 지금 레벨을 처음부터 다시
		UGameplayStatics::OpenLevel(World, FName(*UGameplayStatics::GetCurrentLevelName(World, true)));
	}
}

void URunEndingSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// 첫 조작 감지는 한 번이면 충분
	if (bTimerStarted && InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
		InputProcessor.Reset();
	}

	if (Stage == EStage::None)
	{
		return;
	}

	if (Stage == EStage::NameInput || Stage == EStage::Record)
	{
		BackdropAlpha = FMath::Min(0.72f, BackdropAlpha + DeltaTime * 1.5f);
		return;
	}

	if (Stage == EStage::Credits)
	{
		if (bSkipRequested)
		{
			FinishEnding();
			return;
		}
		UEndingComponent* CS = Settings.Get();
		if (CreditsHoldLeft >= 0.f)
		{
			CreditsHoldLeft -= DeltaTime;
			if (CreditsHoldLeft <= 0.f)
			{
				FinishEnding();
			}
			return;
		}
		const float Speed = (CS ? CS->CreditsScrollSpeed : 80.f) * (bCreditsFast ? (CS ? CS->CreditsHoldSpeedMultiplier : 3.f) : 1.f);
		CreditsOffset += DeltaTime * Speed;
		// 화면 높이 + 크레딧 높이만큼 올라가면 끝
		const float ViewH = Overlay.IsValid() ? Overlay->GetCachedGeometry().GetLocalSize().Y : 1080.f;
		const float ContentH = CreditsWidget.IsValid() ? CreditsWidget->GetDesiredSize().Y : 0.f;
		if (ContentH > 0.f && CreditsOffset >= ViewH + ContentH)
		{
			CreditsHoldLeft = CS ? CS->CreditsEndHold : 1.5f;
			if (CreditsHoldLeft <= 0.f)
			{
				FinishEnding();
			}
		}
		return;
	}

	// 작별: 대사가 서서히 나타나고, 화면이 서서히 검어지고, 끝나면 다음 레벨
	UEndingComponent* S = Settings.Get();
	const float TextIn = S ? S->FarewellFadeInTime : 1.5f;
	const float ScreenOut = S ? S->ScreenFadeOutTime : 3.f;
	const float Total = S ? S->FarewellTotalTime : 5.5f;
	FarewellElapsed += DeltaTime;
	FarewellTextAlpha = FMath::Clamp(FarewellElapsed / FMath::Max(TextIn, 0.01f), 0.f, 1.f);
	// 마지막 0.8초 동안 대사도 사라짐
	const float TextOut = FMath::Clamp((Total - FarewellElapsed) / 0.8f, 0.f, 1.f);
	FarewellTextAlpha = FMath::Min(FarewellTextAlpha, TextOut);
	BackdropAlpha = FMath::Lerp(0.72f, 1.f, FMath::Clamp(FarewellElapsed / FMath::Max(ScreenOut, 0.01f), 0.f, 1.f));

	if (FarewellElapsed >= Total)
	{
		if (S && S->bShowCredits)
		{
			StartCredits();
		}
		else
		{
			FinishEnding();
		}
	}
}

// ---------------------------------------------------------------- 크레딧

TSharedRef<SWidget> URunEndingSubsystem::BuildCredits(const UEndingComponent* S) const
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (!S)
	{
		return Box;
	}
	const FLinearColor White(0.92f, 0.92f, 0.92f, 1.f);

	Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 120.f)
	[
		SNew(STextBlock)
		.Text(S->GameTitle)
		.Justification(ETextJustify::Center)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 60))
		.ColorAndOpacity(RunEndingUI::Gold)
		.ShadowOffset(FVector2D(2.f, 2.f))
		.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f))
	];

	for (const FCreditSection& Section : S->CreditSections)
	{
		if (!Section.Heading.IsEmpty())
		{
			Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, Section.bMajorHeading ? 40.f : 24.f, 0.f, 16.f)
			[
				SNew(STextBlock)
				.Text(Section.Heading)
				.Justification(ETextJustify::Center)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", Section.bMajorHeading ? 32 : 22))
				.ColorAndOpacity(Section.bMajorHeading ? RunEndingUI::Gold : RunEndingUI::Soft)
			];
		}

		const int32 Cols = FMath::Clamp(Section.Columns, 1, 5);
		if (Cols <= 1)
		{
			for (const FString& Line : Section.Lines)
			{
				Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Line))
					.Justification(ETextJustify::Center)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 22))
					.ColorAndOpacity(White)
				];
			}
		}
		else if (Section.Lines.Num() > 0)
		{
			TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel)
				.SlotPadding(FMargin(14.f, 4.f))
				.MinDesiredSlotWidth(300.f);
			for (int32 i = 0; i < Section.Lines.Num(); ++i)
			{
				Grid->AddSlot(i % Cols, i / Cols)
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Section.Lines[i]))
					.Justification(ETextJustify::Center)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 17))
					.ColorAndOpacity(White)
				];
			}
			Box->AddSlot().AutoHeight().HAlign(HAlign_Center)
			[
				Grid
			];
		}

		Box->AddSlot().AutoHeight()
		[
			SNew(SBox).HeightOverride(Section.Lines.Num() > 0 ? 50.f : 0.f)
		];
	}
	return Box;
}

void URunEndingSubsystem::StartCredits()
{
	Stage = EStage::Credits;
	UEndingComponent* S = Settings.Get();
	FarewellTextAlpha = 0.f;
	BackdropAlpha = 1.f;
	CreditsOffset = 0.f;
	CreditsHoldLeft = -1.f;
	bSkipRequested = false;
	bCreditsFast = false;

	CreditsWidget = BuildCredits(S);
	TWeakObjectPtr<URunEndingSubsystem> WeakThis(this);

	// 화면 아래에서 시작해서 위로 올라감
	SetPanelContent(SNullWidget::NullWidget);
	if (Overlay.IsValid())
	{
		StaticCastSharedPtr<SOverlay>(Overlay)->AddSlot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		[
			SNew(SBox)
			.Visibility(EVisibility::HitTestInvisible)
			.RenderTransform_Lambda([WeakThis]()
			{
				const URunEndingSubsystem* Self = WeakThis.Get();
				if (!Self)
				{
					return TOptional<FSlateRenderTransform>();
				}
				const float ViewH = Self->Overlay.IsValid() ? Self->Overlay->GetCachedGeometry().GetLocalSize().Y : 1080.f;
				return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2D(0.f, ViewH - Self->CreditsOffset)));
			})
			[
				CreditsWidget.ToSharedRef()
			]
		];
	}

	PlayUISound(S ? S->CreditsSound.Get() : nullptr);

	if (FSlateApplication::IsInitialized() && !SkipProcessor.IsValid())
	{
		SkipProcessor = MakeShared<FRunCreditsSkipProcessor>([WeakThis]()
		{
			if (URunEndingSubsystem* Self = WeakThis.Get())
			{
				Self->bSkipRequested = true;
			}
		},
		[WeakThis](bool bHeld)
		{
			if (URunEndingSubsystem* Self = WeakThis.Get())
			{
				Self->bCreditsFast = bHeld;
			}
		});
		FSlateApplication::Get().RegisterInputPreProcessor(SkipProcessor);
	}
}

// ---------------------------------------------------------------- UI

void URunEndingSubsystem::EnsureOverlay()
{
	if (Overlay.IsValid())
	{
		return;
	}
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}

	TWeakObjectPtr<URunEndingSubsystem> WeakThis(this);
	Overlay =
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor_Lambda([WeakThis]()
			{
				const URunEndingSubsystem* Self = WeakThis.Get();
				return FSlateColor(FLinearColor(0.f, 0.f, 0.f, Self ? Self->BackdropAlpha : 0.f));
			})
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SAssignNew(PanelSlot, SBox)
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Visibility(EVisibility::HitTestInvisible)
			.Text_Lambda([WeakThis]()
			{
				const URunEndingSubsystem* Self = WeakThis.Get();
				return Self ? Self->FarewellLine : FText::GetEmpty();
			})
			.Justification(ETextJustify::Center)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 34))
			.ColorAndOpacity_Lambda([WeakThis]()
			{
				const URunEndingSubsystem* Self = WeakThis.Get();
				FLinearColor C = RunEndingUI::Gold;
				C.A = Self ? Self->FarewellTextAlpha : 0.f;
				return FSlateColor(C);
			})
		];

	Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 100);
}

void URunEndingSubsystem::RemoveOverlay()
{
	if (!Overlay.IsValid())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	CreditsWidget.Reset();
	PanelSlot.Reset();
	NameBox.Reset();
	ContinueButton.Reset();
}

void URunEndingSubsystem::SetPanelContent(const TSharedRef<SWidget>& Content)
{
	if (PanelSlot.IsValid())
	{
		PanelSlot->SetContent(Content);
	}
}

void URunEndingSubsystem::FocusWidget(const TSharedPtr<SWidget>& Widget)
{
	if (Widget.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocus(Widget, EFocusCause::SetDirectly);
	}
}
