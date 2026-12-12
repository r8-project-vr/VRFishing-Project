// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FishingPreparationActor.generated.h"

class AHandRangeTestPawn;
class UFishingTutorialComponent;
class ULevel;
class UUserWidget;
class UWidgetComponent;
class UWorld;

/** @brief 測定と練習を正式釣りの前に実行する。対象マップの常設レベルに一体だけ配置する。 */
UCLASS()
class VRFISHING_API AFishingPreparationActor : public AActor
{
	GENERATED_BODY()

public:
	AFishingPreparationActor();

	/** @brief ワールド内の準備アクターを、BeginPlay の実行順序に依存せず取得する。 */
	static AFishingPreparationActor* FindInWorld(const UWorld* World);

	/** @brief 測定、練習、正式釣りへの切り替え待機中は true を返す。 */
	static bool IsPreparing(const UWorld* World);

	UFishingTutorialComponent* GetTutorialComponent() const { return TutorialComponent; }

	/** @brief 練習段階のみスキップできる。測定結果とプレイヤー Pawn は引き継ぐ。 */
	UFUNCTION(BlueprintCallable, Category = "Fishing|Preparation")
	void SkipTutorial();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class EPreparationStage : uint8
	{
		Measuring,
		Tutorial,
		StartingFishing,
		Fishing
	};

	UFUNCTION()
	void HandleTutorialCompleted();

	void QueueFormalFishing();
	void StartFormalFishing();
	void SuspendFormalHud(ULevel* Level, UWorld* World);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fishing|Preparation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UFishingTutorialComponent> TutorialComponent;

	/** @brief 結果が確定してから再測定を受け付ける時間 [秒]。 */
	UPROPERTY(EditAnywhere, Category = "Fishing|Preparation", meta = (ClampMin = "0.0", Units = "s"))
	float RemeasurementWindowSeconds = 3.0f;

	UPROPERTY(Transient)
	TMap<TObjectPtr<UWidgetComponent>, TSubclassOf<UUserWidget>> SuspendedHudComponents;

	TWeakObjectPtr<AHandRangeTestPawn> MeasurementActor;
	EPreparationStage Stage = EPreparationStage::Measuring;
	float MeasurementResultSeconds = 0.0f;
	uint64 StartFishingRequestedFrame = 0;
	FDelegateHandle LevelAddedHandle;
};
