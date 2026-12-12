// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Lee/Actor/FishingPromptData.h"
#include "Lee/component/FishingTutorialComponent.h"
#include "FishingTutorialGameMode.generated.h"

class UInputAction;
class USceneComponent;
class USoundBase;
class UWidgetComponent;

/** @brief 独立チュートリアル用の既存 Blueprint 設定を保持し、進行をコンポーネントに委譲する。 */
UCLASS()
class VRFISHING_API AFishingTutorialGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFishingTutorialGameMode();

	/** @brief 独立チュートリアルまたは本編開始前の準備中かを判定する。 */
	static bool IsTutorialWorld(const UWorld* InWorld);

	/** @brief 既存の独立チュートリアルの入力モードを返す。 */
	bool IsDesktopInput() const;

	/** @brief 独立チュートリアルの既存 Blueprint 完了イベント。 */
	UPROPERTY(BlueprintAssignable, Category = "Tutorial|Events")
	FOnTutorialCompleted OnTutorialCompleted;

protected:
	virtual void BeginPlay() override;

private:
	friend class UFishingTutorialComponent;

	UFUNCTION()
	void HandleTutorialCompleted();

	UPROPERTY(VisibleAnywhere, Category = "Tutorial")
	TObjectPtr<UFishingTutorialComponent> TutorialComponent;

	/** @brief パネル配置の基準ルート */
	UPROPERTY(VisibleAnywhere, Category = "Tutorial|Panel")
	TObjectPtr<USceneComponent> PanelRoot = nullptr;

	/** @brief 世界空間パネル */
	UPROPERTY(VisibleAnywhere, Category = "Tutorial|Panel")
	TObjectPtr<UWidgetComponent> TutorialPanel = nullptr;

	/** @brief パネルまでの前方距離 [cm]（所有確定直後のカメラ位置から正面へ） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Panel", meta = (ClampMin = "60.0"))
	float PanelDistanceAhead = 175.0f;

	/** @brief パネルの上下オフセット [cm]（カメラ高さ基準。正=上） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Panel")
	float PanelOffsetUp = -15.0f;

	/** @brief パネルの世界倍率 [cm/px]。DrawSize 1280x720 × 0.095 ≒ 122x68cm */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Panel", meta = (ClampMin = "0.01"))
	float PanelWorldScale = 0.095f;

	/** @brief デスクトップ練習モードのパネル世界倍率 [cm/px]（実機より大きくして画面で読みやすくする。このとき垂直オフセットは 0 でカメラ高さの中央へ置く） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Panel", meta = (ClampMin = "0.01"))
	float DesktopPanelWorldScale = 0.145f;

	/** @brief パネル全体の明るさの乗数（WidgetComponent の色乗算。全面ハイライトの白飛びを抑える。透過させないため Alpha は 1 固定） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Panel", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PanelBrightnessMultiplier = 0.50f;

	/** @brief パネルの描画寸法 [px]（DrawSize。チュートリアル Widget はこの寸法に合わせて拡縮する） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Panel")
	FVector2D PanelDrawSize = FVector2D(1280.0f, 720.0f);

	/** @brief パネルに載せるチュートリアル Widget のクラス。子 Blueprint の Class Defaults で見た目を調整したものへ差し替えられる */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Panel")
	TSubclassOf<UFishingTutorialPanelWidget> PanelWidgetClass = nullptr;

	/** @brief レベルに置いた AFishingTutorialPanelActor を優先して使うか（2026-12-02 追加。false なら常に従来のカメラ相対配置） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Panel")
	bool bPreferLevelPanelActor = true;

	/** @brief レベルにパネル Actor が複数あるときに選ぶ相手の PanelId（None なら使える候補のうちカメラに最も近い 1 つ。Warning に全候補を出す） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Panel")
	FName PreferredPanelActorId = NAME_None;

	/** @brief 共用アセットが無い場合に使う既存 Blueprint の案内文。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tutorial|Texts", meta = (AllowPrivateAccess = "true"))
	FTutorialPromptTexts Texts;

	/** @brief 「きみの ばん」のカードを最短で表示する秒数（素早く正解してもこの時間は提示を保ち、満たしてから次の段へ切替える。2026-12-01 に 1.2→3.0 へ延長）。上下練習の遅れ・先行の矯正だけはこの時間より早く出す（2026-12-01） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Progress", meta = (ClampMin = "0.0"))
	float PracticeCardHoldSeconds = 3.0f;

	/** @brief 通過後に次の段へ進むまでの提示秒（2026-12-01 に 1.0→1.6 へ延長） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Progress", meta = (ClampMin = "0.1"))
	float PassedHoldSeconds = 1.6f;

	/** @brief リールの通過に必要な連続 Good 判定数（OnRPMCalculated 実イベント基準） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Progress", meta = (ClampMin = "1"))
	int32 ReelGoodStreakRequired = 2;

	/** @brief 上下練習で「矢印に遅れている／先に行っている」とみなす手と矢印の距離（全目盛り比率） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Progress", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float GuideLagThreshold = 0.12f;

	/** @brief リール練習で、こぎ初めの促しを出すまでの無入力秒 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Progress", meta = (ClampMin = "0.0"))
	float ReelStartPromptDelaySeconds = 1.6f;

	/** @brief リール練習で、入力が止まったとみなす無入力秒（基線をやり直して「もういちど」を出す） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Progress", meta = (ClampMin = "0.5"))
	float ReelStopPromptDelaySeconds = 2.0f;

	/** @brief 実機モードで自転車の運動状態を「新鮮」（こいでいる）とみなす受信経過秒 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Progress", meta = (ClampMin = "0.2"))
	float BicycleSnapshotFreshSeconds = 1.5f;

	/** @brief デスクトップ練習で、ペダル機体の回転表示を「入力あり」とみなす最後の入力からの経過秒（これを過ぎると機体は減衰して止まる。2026-12-01 追加） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Progress", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float ReelVisualStopSeconds = 0.35f;

	/** @brief 最初の 1 回転を測っている間（速度の判定読みがまだ無い間）のペダル機体の表示速度 [RPM]（保守の中低速。2026-12-01 追加） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Progress", meta = (ClampMin = "1.0", ClampMax = "120.0"))
	float ReelFirstTurnDisplayRPM = 20.0f;

	/** @brief 見本の最初に静止する秒（すべての段で共通） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Demo", meta = (ClampMin = "0.0"))
	float DemoLeadSeconds = 0.45f;

	/** @brief 見本が終わってから練習へ進むまでの静止秒 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Demo", meta = (ClampMin = "0.0"))
	float DemoTailSeconds = 0.35f;

	/** @brief 見本の最短表示秒（自然な見本がこれより短いときは、最後に到達した姿のまま安定して見せる。2026-12-01 追加） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Demo", meta = (ClampMin = "0.0"))
	float DemoMinSeconds = 3.0f;

	/** @brief リール（ペダルこぎ）の見本の最短表示秒（適正速度の回転を見せ続ける。既定は 5.5 秒＝尾部条件より長くする。2026-12-01 追加） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Demo", meta = (ClampMin = "0.0"))
	float ReelDemoMinSeconds = 5.5f;

	/** @brief 準備の見本: 腕を下ろすのに掛ける秒 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Demo", meta = (ClampMin = "0.1"))
	float ReadyDemoLowerSeconds = 1.5f;

	/** @brief つりあげの見本: 腕を上げるのに掛ける秒 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Demo", meta = (ClampMin = "0.1"))
	float CatchingDemoRaiseSeconds = 1.5f;

	/** @brief リールの見本: 針が適正区間へ動くのに掛ける秒 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Demo", meta = (ClampMin = "0.1"))
	float ReelDemoSweepSeconds = 1.2f;

	/** @brief リールの見本: 適正区間内で針を少し動かす秒（2 回目以降の達成を作る） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Demo", meta = (ClampMin = "0.05"))
	float ReelDemoDipSeconds = 0.45f;

	/** @brief リールの見本: 適正で保つ秒 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Demo", meta = (ClampMin = "0.05"))
	float ReelDemoHoldSeconds = 0.7f;

	/** @brief BGM（ループ資産。低音量で再生） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio")
	TObjectPtr<USoundBase> BgmSound = nullptr;

	/** @brief 見本開始・練習開始・最初の速度適正の音 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio")
	TObjectPtr<USoundBase> ArmCueSound = nullptr;

	/** @brief 遅すぎ矯正音 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio")
	TObjectPtr<USoundBase> TooSlowSound = nullptr;

	/** @brief 速すぎ矯正音 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio")
	TObjectPtr<USoundBase> TooFastSound = nullptr;

	/** @brief 段通過音（他の短音へ割り込める） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio")
	TObjectPtr<USoundBase> PassedSound = nullptr;

	/** @brief BGM 音量倍率 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BgmVolumeMultiplier = 0.35f;

	/** @brief 短音を鳴らす瞬間の BGM 音量倍率（一瞬だけ下げる） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BgmDuckedMultiplier = 0.12f;

	/** @brief BGM を下げてから戻すまでの秒数 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio", meta = (ClampMin = "0.1"))
	float BgmDuckSeconds = 0.6f;

	/** @brief 見本開始・練習開始の音の音量倍率 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ArmCueVolume = 0.65f;

	/** @brief 最初の速度適正の音の音量倍率（見本開始より軽め） */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FirstGoodCueVolume = 0.5f;

	/** @brief 通過音の音量倍率 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PassedCueVolume = 0.82f;

	/** @brief 矯正音（遅すぎ・速すぎ）の音量倍率 */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CorrectionCueVolume = 1.0f;

	/** @brief 再練習用アクション。既定で IA_DebugTitleConfirm（A ボタン）を読み込む */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Input")
	TObjectPtr<UInputAction> RestartAction = nullptr;

};
