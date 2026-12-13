// InteractNoteSubsystem.h
// InteractNoteComponent가 붙은 오브젝트에 다가가서 F를 누르면 글 UI를 띄우는 월드 서브시스템.
// - 캐릭터/입력 매핑 에셋을 건드리지 않음 (매 프레임 F 키 상태를 직접 확인)
// - UI는 Slate로 코드에서 직접 그림 (위젯 블루프린트 없음)
// - 미니어처: 맵 위쪽 멀리에 메시 + 씬 캡처를 띄워 렌더 타깃으로 찍어서 UI 이미지로 표시
// - 열려 있는 동안 이동/시점/다른 입력(빛 발사 등)을 막음

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Styling/SlateBrush.h"
#include "InteractNoteSubsystem.generated.h"

class UInteractNoteComponent;
class UInteractableComponent;
class APlayerController;
class UStaticMeshComponent;
class USceneCaptureComponent2D;
class UPointLightComponent;
class UTextureRenderTarget2D;
class UInputComponent;
class SWidget;
class STextBlock;
class SBox;

UCLASS()
class UPLIGHTNOW_API UInteractNoteSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	void RegisterInteractable(UInteractableComponent* Interactable);
	void UnregisterInteractable(UInteractableComponent* Interactable);

	bool IsNoteOpen() const { return bOpen; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UInteractableComponent* FindTarget(APlayerController* PC) const;
	void ShowToast(const FText& Message, float Duration);
	void OpenNote(APlayerController* PC, UInteractNoteComponent* Note);
	void CloseNote();

	void EnsureWidgets();
	void RemoveWidgets();

	void EnsurePreviewStudio(const FVector& NearLocation);
	void UpdatePreview(float DeltaTime);

	TArray<TWeakObjectPtr<UInteractableComponent>> Interactables;
	TWeakObjectPtr<UInteractNoteComponent> OpenedNote;
	TWeakObjectPtr<APlayerController> OpenedPC;
	bool bOpen = false;

	// ---------- 미니어처 ----------
	UPROPERTY(Transient)
	TObjectPtr<AActor> PreviewActor;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> PreviewMeshComp;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> PreviewCapture;

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> PreviewLight;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> PreviewTarget;

	FVector StudioCenter = FVector::ZeroVector;
	float PreviewYaw = 0.f;
	float PreviewSpeed = 45.f;
	FSlateBrush PreviewBrush;

	// ---------- 입력 막기 ----------
	UPROPERTY(Transient)
	TObjectPtr<UInputComponent> BlockInput;

	// ---------- UI ----------
	TSharedPtr<SWidget> PromptWidget;
	TSharedPtr<STextBlock> PromptText;
	TSharedPtr<SWidget> ToastWidget;
	TSharedPtr<STextBlock> ToastText;
	float ToastTimeLeft = 0.f;
	TSharedPtr<SWidget> PanelWidget;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> BodyText;
	TSharedPtr<SBox> PreviewBox;
	bool bWidgetsAdded = false;
};
