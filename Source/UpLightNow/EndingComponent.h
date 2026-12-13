// EndingComponent.h
// 엔딩(종막) 설정. 같은 액터의 Interact Note(예: Celestial_Map_Altar_1의 "종막")에 붙여서 씀.
// 흐름:
//  1) 레벨 시작 후 플레이어의 첫 조작(키/마우스 버튼/패드)부터 시간을 잼 (화면에는 표시하지 않음)
//  2) 타이머 종료: 빛 다리(LightBlockSequencer)의 마지막 블럭을 밟는 순간 (bStopRunTimerOnLastBlock)
//     그 전에 멈추지 않았다면 같은 액터의 Interact Note 팝업이 열리는 순간 종료
//  3) 팝업을 닫으면 이름 입력 ("수행자의 이름은 무엇인가?")
//  4) 기록 표시 (이름 : 시간 + 역대 기록)
//  5) 작별 대사와 함께 페이드 아웃 -> 엔딩 크레딧(아래에서 위로 올라감, 마우스를 누르고 있으면 빠르게, Esc로 건너뛰기) -> ReturnLevel로 이동 (비워 두면 지금 레벨을 처음부터 다시 엶)
// 기록은 SaveGame 슬롯 "RunRecords"에 저장됨 (Saved/SaveGames/RunRecords.sav)

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EndingComponent.generated.h"

class UInteractNoteComponent;
class USoundBase;

/** 엔딩 크레딧의 한 묶음 (제목 + 줄들) */
USTRUCT(BlueprintType)
struct FCreditSection
{
	GENERATED_BODY()

	/** 묶음 제목 (비워 두면 제목 없음) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Credits")
	FText Heading;

	/** 켜면 큰 제목, 끄면 작은 제목 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Credits")
	bool bMajorHeading = true;

	/** 내용 (한 줄씩, 가운데 정렬) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Credits")
	TArray<FString> Lines;

	/** 몇 열로 나눠 보여줄지 (긴 목록용) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Credits", meta = (ClampMin = "1", ClampMax = "5"))
	int32 Columns = 1;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRunRecorded, const FString&, PlayerName, float, Seconds);

UCLASS(ClassGroup = (Interaction), meta = (BlueprintSpawnableComponent, DisplayName = "Ending"))
class UPLIGHTNOW_API UEndingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEndingComponent();

	/** 이름 입력 질문 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Text")
	FText NameQuestion;

	/** 이름을 비워 두고 확인했을 때 쓸 이름 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Text")
	FString DefaultName;

	/** 기록 화면 제목 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Text")
	FText RecordTitle;

	/** 마지막 작별 대사 (페이드 아웃과 함께) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Text", meta = (MultiLine = true))
	FText FarewellText;

	/** 이름 최대 글자 수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending", meta = (ClampMin = "1", ClampMax = "40"))
	int32 MaxNameLength = 12;

	/** 기록 화면에 보여줄 역대 기록 수 (0 = 내 기록만) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending", meta = (ClampMin = "0", ClampMax = "20"))
	int32 LeaderboardCount = 5;

	/** 작별 대사가 나타나는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Fade", meta = (ClampMin = "0.1"))
	float FarewellFadeInTime = 1.5f;

	/** 화면이 완전히 검게 되기까지 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Fade", meta = (ClampMin = "0.1"))
	float ScreenFadeOutTime = 3.f;

	/** 작별 대사 시작부터 다음 레벨로 넘어가기까지 전체 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Fade", meta = (ClampMin = "0.5"))
	float FarewellTotalTime = 5.5f;

	/** 작별 뒤 엔딩 크레딧을 보여줌 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Credits")
	bool bShowCredits = true;

	/** 크레딧 맨 위 게임 이름 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Credits")
	FText GameTitle;

	/** 크레딧 내용 (위에서부터 순서대로) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Credits")
	TArray<FCreditSection> CreditSections;

	/** 크레딧이 올라가는 속도 (화면 단위/초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Credits", meta = (ClampMin = "10"))
	float CreditsScrollSpeed = 80.f;

	/** 마우스 버튼을 누르고 있는 동안 크레딧 속도 배수 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Credits", meta = (ClampMin = "1"))
	float CreditsHoldSpeedMultiplier = 3.f;

	/** 크레딧이 다 올라간 뒤 다음 레벨까지 기다리는 시간 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Credits", meta = (ClampMin = "0"))
	float CreditsEndHold = 1.5f;

	/** 크레딧 배경 음악/소리 (크레딧 시작 때 한 번 재생) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Sound")
	TObjectPtr<USoundBase> CreditsSound;

	/** 엔딩 후 이동할 레벨 (시작 화면이 생기면 여기에 지정). 비워 두면 지금 레벨을 다시 엶 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending")
	TSoftObjectPtr<UWorld> ReturnLevel;

	/** 이름 확인 / 기록 화면 넘길 때 소리 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Sound")
	TObjectPtr<USoundBase> ConfirmSound;

	/** 작별 대사가 나올 때 소리 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ending|Sound")
	TObjectPtr<USoundBase> FarewellSound;

	/** 기록이 저장될 때 (이름, 초) */
	UPROPERTY(BlueprintAssignable, Category = "Ending")
	FOnRunRecorded OnRunRecorded;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleNoteOpened(UInteractNoteComponent* Note);

	UFUNCTION()
	void HandleNoteClosed(UInteractNoteComponent* Note);
};
