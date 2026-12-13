// RunEndingSubsystem.h
// 플레이 시간 측정 + 엔딩 화면(이름 입력 -> 기록 -> 작별 페이드 아웃)을 담당하는 월드 서브시스템.
// - 시간: Ending 컴포넌트가 있는 레벨에서, 첫 조작(키/마우스 버튼/패드 입력)부터 실제 시간으로 잼
// - UI는 Slate로 코드에서 직접 그림
// - 기록: USaveGame 슬롯 "RunRecords"

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/WorldSubsystem.h"
#include "RunEndingSubsystem.generated.h"

class UEndingComponent;
class SWidget;
class SVerticalBox;
class SEditableTextBox;
class SButton;
class IInputProcessor;

USTRUCT(BlueprintType)
struct FRunRecord
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run Record")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run Record")
	float Seconds = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Run Record")
	FDateTime Date;
};

UCLASS()
class UPLIGHTNOW_API URunRecordSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TArray<FRunRecord> Records;
};

UCLASS()
class UPLIGHTNOW_API URunEndingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static const TCHAR* SaveSlotName;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** 이 레벨에서 시간을 재기 시작할 준비 (첫 조작 때 시작) */
	void ArmTimer();

	/** 타이머 종료 (기록 확정). 이미 멈췄으면 무시 */
	void StopTimer();

	/** 엔딩 화면 시작 */
	void BeginEnding(UEndingComponent* Settings);

	bool IsTimerRunning() const { return bTimerStarted && !bTimerStopped; }
	bool IsEndingActive() const { return Stage != EStage::None; }

	/** 지금까지 걸린 시간(초). 멈췄으면 확정된 기록 */
	float GetElapsedSeconds() const;

	/** 화면용 시간 문자열 (예: 12:34.56 / 1:02:03.45) */
	static FString FormatTime(float Seconds);

	static bool IsEndingActiveIn(const UWorld* World);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EStage : uint8 { None, NameInput, Record, Farewell, Credits };

	void OnFirstInput();
	void SubmitName(const FString& InName);
	void ShowRecord();
	void StartFarewell();
	void StartCredits();
	TSharedRef<SWidget> BuildCredits(const UEndingComponent* S) const;
	void FinishEnding();
	void PlayUISound(class USoundBase* Sound) const;

	void EnsureOverlay();
	void RemoveOverlay();
	void SetPanelContent(const TSharedRef<SWidget>& Content);
	void FocusWidget(const TSharedPtr<SWidget>& Widget);

	TArray<FRunRecord> SaveRecord(const FRunRecord& Record, int32& OutIndex) const;

	TSharedPtr<IInputProcessor> InputProcessor;
	bool bArmed = false;
	bool bTimerStarted = false;
	bool bTimerStopped = false;
	double StartTime = 0.0;
	float FinalSeconds = 0.f;

	EStage Stage = EStage::None;
	TWeakObjectPtr<UEndingComponent> Settings;
	FString PlayerName;
	float FarewellElapsed = 0.f;

	TSharedPtr<SWidget> Overlay;
	TSharedPtr<class SBox> PanelSlot;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SButton> ContinueButton;
	float BackdropAlpha = 0.f;
	float FarewellTextAlpha = 0.f;
	FText FarewellLine;

	// ---------- 크레딧 ----------
	TSharedPtr<SWidget> CreditsWidget;
	TSharedPtr<IInputProcessor> SkipProcessor;
	float CreditsOffset = 0.f;
	float CreditsHoldLeft = -1.f;
	bool bSkipRequested = false;
	bool bCreditsFast = false;
};
