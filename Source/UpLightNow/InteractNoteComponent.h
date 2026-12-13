// InteractNoteComponent.h
// 상호작용하면 글(제목 + 본문)을 UI로 띄우는 컴포넌트.
// - 맵에 놓인 아무 오브젝트에 디테일 패널 "+ 추가 → Interact Note"로 붙이고, 제목/본문을 오브젝트마다 따로 입력
// - 플레이어가 가까이 가서 F를 누르면 UInteractNoteSubsystem이 UI를 띄움 (캐릭터 코드 수정 없음)
// - 미니어처: bShowPreview를 켜면 UI 위쪽에 이 오브젝트의 메시가 돌아감

#pragma once

#include "CoreMinimal.h"
#include "InteractableComponent.h"
#include "InteractNoteComponent.generated.h"

class UStaticMesh;
class USoundBase;
class UWorld;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnInteractNoteEvent, class UInteractNoteComponent*, Note);

UCLASS(ClassGroup = (Interaction), meta = (BlueprintSpawnableComponent, DisplayName = "Interact Note"))
class UPLIGHTNOW_API UInteractNoteComponent : public UInteractableComponent
{
	GENERATED_BODY()

public:
	UInteractNoteComponent();

	/** UI 제목. 비워두면 아웃라이너 이름을 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note")
	FText Title;

	/** UI 본문 (여러 줄 가능, Shift+Enter로 줄바꿈) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note", meta = (MultiLine = true))
	FText Body;

	/** UI 위쪽에 이 오브젝트의 미니어처를 돌려서 보여줄지 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note|Preview")
	bool bShowPreview = true;

	/** 미니어처로 보여줄 메시. 비워두면 이 오브젝트의 스태틱 메시를 사용 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note|Preview", meta = (EditCondition = "bShowPreview"))
	TObjectPtr<UStaticMesh> PreviewMeshOverride;

	/** 미니어처 회전 속도 (도/초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note|Preview", meta = (EditCondition = "bShowPreview"))
	float PreviewRotateSpeed = 45.f;

	// ---------- 7. 팝업 사운드 (비워 두면 소리 없음) ----------
	/** 팝업이 열릴 때 (오브젝트 위치) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note|Sound")
	TObjectPtr<USoundBase> PopupOpenSound;

	/** 팝업을 닫을 때 (오브젝트 위치) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note|Sound")
	TObjectPtr<USoundBase> PopupCloseSound;

	// ---------- 닫은 뒤 동작 (엔딩 등) ----------
	/** 켜면 팝업을 닫은 뒤 LevelToOpen 레벨로 넘어감 (엔딩씬 등) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note|After Close")
	bool bOpenLevelAfterClose = false;

	/** 닫은 뒤 넘어갈 레벨 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note|After Close", meta = (EditCondition = "bOpenLevelAfterClose"))
	TSoftObjectPtr<UWorld> LevelToOpen;

	/** 닫고 나서 레벨을 넘기기까지 대기 (초) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interact Note|After Close", meta = (ClampMin = "0", EditCondition = "bOpenLevelAfterClose"))
	float OpenLevelDelay = 0.5f;

	/** 팝업이 열렸을 때 / 닫혔을 때 (레벨 블루프린트 등에서 연출을 붙일 때 사용. 엔딩 컷신 재생 등) */
	UPROPERTY(BlueprintAssignable, Category = "Interact Note|Events")
	FOnInteractNoteEvent OnNoteOpened;

	UPROPERTY(BlueprintAssignable, Category = "Interact Note|Events")
	FOnInteractNoteEvent OnNoteClosed;

	UStaticMesh* GetPreviewMesh() const;
	FText GetDisplayTitle() const;
};
