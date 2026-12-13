// BeamMirror.h
// 이 인터페이스를 구현한 액터(C++ 또는 블루프린트)는 빛줄기를 반사하는 "거울"로 취급됩니다.
// 인터페이스 대신 액터 태그("Mirror")만 붙여도 동작합니다 (ATeleportCharacter::MirrorTag).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BeamMirror.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UBeamMirror : public UInterface
{
	GENERATED_BODY()
};

class UPLIGHTNOW_API IBeamMirror
{
	GENERATED_BODY()
	// 현재는 마커 역할만 합니다. 필요하면 반사 시 이벤트 등을 여기에 추가하세요.
};
