// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/Actor/FishingPreparationActor.h"

#include "Components/SceneComponent.h"
#include "Components/WidgetComponent.h"
#include "CoreGlobals.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Lee/Actor/HandRangeTestPawn.h"
#include "Lee/Actor/FishingTutorialPanelActor.h"
#include "Lee/component/FishingTutorialComponent.h"
#include "Lee/widget/FishFightMeterWidget.h"
#include "Tanimura/Actor/VRPawn.h"
#include "Tanimura/FishingGameModeBase.h"
#include "VRFishingLog.h"

AFishingPreparationActor::AFishingPreparationActor()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot")));
	TutorialComponent = CreateDefaultSubobject<UFishingTutorialComponent>(TEXT("FishingTutorial"));
}

AFishingPreparationActor* AFishingPreparationActor::FindInWorld(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}

	TActorIterator<AFishingPreparationActor> It(World);
	return It ? *It : nullptr;
}

bool AFishingPreparationActor::IsPreparing(const UWorld* World)
{
	const AFishingPreparationActor* Preparation = FindInWorld(World);
	return Preparation && Preparation->Stage != EPreparationStage::Fishing;
}

void AFishingPreparationActor::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::SuspendFormalHud);
	for (ULevel* Level : World->GetLevels())
	{
		SuspendFormalHud(Level, World);
	}

	for (AHandRangeTestPawn* Panel : TActorRange<AHandRangeTestPawn>(World))
	{
		if (Panel->IsEnabledForMeasurement())
		{
			MeasurementActor = Panel;
			break;
		}
	}

	TutorialComponent->OnTutorialCompleted.AddUniqueDynamic(this, &ThisClass::HandleTutorialCompleted);
}

void AFishingPreparationActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	TutorialComponent->OnTutorialCompleted.RemoveDynamic(this, &ThisClass::HandleTutorialCompleted);
	Super::EndPlay(EndPlayReason);
}

void AFishingPreparationActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Stage == EPreparationStage::StartingFishing)
	{
		if (GFrameCounter > StartFishingRequestedFrame)
		{
			StartFormalFishing();
		}
		return;
	}

	if (Stage == EPreparationStage::Tutorial)
	{
		APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		if (Controller && Controller->WasInputKeyJustPressed(EKeys::K))
		{
			SkipTutorial();
		}
		return;
	}

	if (Stage != EPreparationStage::Measuring)
	{
		return;
	}

	if (AHandRangeTestPawn* Measurement = MeasurementActor.Get())
	{
		if (!Measurement->IsMeasurementComplete())
		{
			MeasurementResultSeconds = 0.0f;
			return;
		}
		MeasurementResultSeconds += DeltaSeconds;
		if (MeasurementResultSeconds < RemeasurementWindowSeconds)
		{
			return;
		}
		Measurement->FinishMeasurement();
	}

	/** @brief 統合レベルでは配置されている有効なパネルだけを使い、未配置の練習画面を自動生成しない。 */
	for (AFishingTutorialPanelActor* Panel : TActorRange<AFishingTutorialPanelActor>(GetWorld()))
	{
		if (Panel->IsEnabledForTutorial())
		{
			Stage = EPreparationStage::Tutorial;
			TutorialComponent->StartTutorial();
			return;
		}
	}

	QueueFormalFishing();
}

void AFishingPreparationActor::SkipTutorial()
{
	HandleTutorialCompleted();
}

void AFishingPreparationActor::HandleTutorialCompleted()
{
	if (Stage == EPreparationStage::Tutorial)
	{
		QueueFormalFishing();
	}
}

void AFishingPreparationActor::QueueFormalFishing()
{
	/** @brief 練習コンポーネントの完了通知が戻ってから、次のフレームで停止する。 */
	Stage = EPreparationStage::StartingFishing;
	StartFishingRequestedFrame = GFrameCounter;
}

void AFishingPreparationActor::StartFormalFishing()
{
	UWorld* World = GetWorld();
	AFishingGameModeBase* GameMode = World->GetAuthGameMode<AFishingGameModeBase>();
	if (!GameMode)
	{
		UE_LOG(LogFishing, Error, TEXT("[FishingPreparation] The preparation map requires AFishingGameModeBase."));
		SetActorTickEnabled(false);
		return;
	}

	APlayerController* Controller = World->GetFirstPlayerController();
	AVRPawn* Pawn = Controller ? Cast<AVRPawn>(Controller->GetPawn()) : nullptr;
	if (!Pawn)
	{
		return;
	}

	TutorialComponent->StopTutorial();
	Stage = EPreparationStage::Fishing;
	SetActorTickEnabled(false);
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);

	GameMode->StartFormalFishing();
	for (const auto& [Component, WidgetClass] : SuspendedHudComponents)
	{
		if (IsValid(Component.Get()))
		{
			Component->SetWidgetClass(WidgetClass);
		}
	}
	SuspendedHudComponents.Reset();
	Pawn->StartFormalFishing();

	UE_LOG(LogFishing, Log, TEXT("[FishingPreparation] Formal fishing started with %s."), *Pawn->GetName());
}

void AFishingPreparationActor::SuspendFormalHud(ULevel* Level, UWorld* World)
{
	if (!Level || World != GetWorld() || Stage == EPreparationStage::Fishing)
	{
		return;
	}

	for (AActor* Actor : Level->Actors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}

		TInlineComponentArray<UWidgetComponent*> Components(Actor);
		for (UWidgetComponent* Component : Components)
		{
			const TSubclassOf<UUserWidget> WidgetClass = Component->GetWidgetClass();
			if (WidgetClass && WidgetClass->IsChildOf(UFishFightMeterWidget::StaticClass()))
			{
				/** @brief 練習中の HUD インスタンスを外し、正式開始時に元のクラスで構築し直す。 */
				SuspendedHudComponents.Add(Component, WidgetClass);
				Component->SetWidgetClass(nullptr);
				if (Component->GetUserWidgetObject())
				{
					Component->SetWidget(nullptr);
				}
			}
		}
	}
}
