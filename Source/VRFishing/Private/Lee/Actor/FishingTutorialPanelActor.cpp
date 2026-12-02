// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/Actor/FishingTutorialPanelActor.h"

#include "Components/SceneComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "Lee/widget/FishingTutorialPanelWidget.h"

AFishingTutorialPanelActor::AFishingTutorialPanelActor(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;

	// 根は独立した SceneComponent：レベルで編集する Actor の Transform（位置・向き）は根へ入り、
	// パネルの倍率と向きは子コンポーネントの相対値として保持される（Actor を動かしても置き換わらない）
	PanelRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PanelRoot"));
	SetRootComponent(PanelRoot);

	PanelWidgetComponent = CreateDefaultSubobject<UWidgetComponent>(TEXT("PanelWidgetComponent"));
	PanelWidgetComponent->SetupAttachment(PanelRoot);
	PanelWidgetComponent->SetWidgetSpace(EWidgetSpace::World);
	PanelWidgetComponent->SetDrawSize(FVector2D(1280.0f, 720.0f));
	PanelWidgetComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PanelWidgetComponent->SetGenerateOverlapEvents(false);
	PanelWidgetComponent->SetWindowFocusable(false);
	PanelWidgetComponent->SetTickWhenOffscreen(true);
	// パネルはプレイヤーを向く：WidgetComponent の正面は +X なので、Actor の +X を「見る人から遠ざかる向き」にする
	PanelWidgetComponent->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	PanelWidgetComponent->SetRelativeScale3D(FVector(0.095f));

	// 預覧用の既定クラスはネイティブのチュートリアル Widget（子 WBP へ差し替え推奨）
	PanelWidgetComponent->SetWidgetClass(UFishingTutorialPanelWidget::StaticClass());
	PanelWidgetComponent->SetTintColorAndOpacity(FLinearColor(BrightnessMultiplier, BrightnessMultiplier, BrightnessMultiplier, 1.0f));
}

void AFishingTutorialPanelActor::BeginPlay()
{
	Super::BeginPlay();

	// BeginPlay で WidgetComponent が自分の WidgetClass から作る Widget は預覧用で、チュートリアルの中身は無い。
	// GameMode が SetTutorialWidget で載せるまで隠す（エディタでは BeginPlay が走らないため預覧は表示のまま）
	bTutorialWidgetAssigned = false;
	if (PanelWidgetComponent)
	{
		PanelWidgetComponent->SetVisibility(false, true);
	}
}

void AFishingTutorialPanelActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 明るさの乗数を色乗算へ反映する（プロパティを動かしたらレベルビューポートの預覧も追従する）
	if (PanelWidgetComponent)
	{
		PanelWidgetComponent->SetTintColorAndOpacity(FLinearColor(BrightnessMultiplier, BrightnessMultiplier, BrightnessMultiplier, 1.0f));
	}
}

void AFishingTutorialPanelActor::SetTutorialWidget(UUserWidget* InWidget)
{
	if (!PanelWidgetComponent)
	{
		return;
	}

	// チュートリアルの中身があるときだけ表示する。null で外したときはゲーム中なら隠し、
	// エディタでは預覧（WidgetClass の Widget）を表示のまま残す
	bTutorialWidgetAssigned = (InWidget != nullptr);
	PanelWidgetComponent->SetWidget(InWidget);
	if (bTutorialWidgetAssigned)
	{
		PanelWidgetComponent->SetVisibility(true, true);
	}
	else
	{
		const UWorld* World = GetWorld();
		if (World && World->IsGameWorld())
		{
			PanelWidgetComponent->SetVisibility(false, true);
		}
	}
}

FVector2D AFishingTutorialPanelActor::GetDrawSize() const
{
	return PanelWidgetComponent ? PanelWidgetComponent->GetDrawSize() : FVector2D(1280.0f, 720.0f);
}

UClass* AFishingTutorialPanelActor::GetAuthoredWidgetClass() const
{
	return PanelWidgetComponent ? PanelWidgetComponent->GetWidgetClass().Get() : nullptr;
}
