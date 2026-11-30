// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "InputAction.h"
#include "Lee/widget/ArmGuideWidget.h"
#include "Lee/component/HandRangeMeasurementComponent.h"
#include "HandRangeTestPawn.generated.h"

class APlayerController;
class UEnhancedInputComponent;
class USceneComponent;
class UWidgetComponent;

/**
 * @brief 手部可動範囲測定の観察 Actor（地図配置用に APawn の型を保つ）。
 * @note 手・入力・追跡起点はすべて正式 Pawn（/Game/XRFramework/Blueprints/BP_XRPawn）が担い、
 *       本 Actor は所有も入力も持たない。正式 Pawn の既存センサ（UHandHeightDetectorComponent）と
 *       橋渡し（UArmTrackerBridgeComponent）を測定（UHandRangeMeasurementComponent）へ結び付け、
 *       結果をガイドパネルへ出すだけ。手位置の写像・マッピングはここでは一切行わない。
 * @note マップへそのまま配置して使う（Auto Possess は無効）。測定パラメータは配置インスタンスの
 *       HandRangeMeasurement コンポーネントで調整する。
 * @note 操作: A ボタン（IA_DebugTitleConfirm）またはキーボードの R で再測定（入力は消費しない）。
 */
UCLASS()
class VRFISHING_API AHandRangeTestPawn : public APawn
{
	GENERATED_BODY()

public:
	/** @brief コンストラクタ。測定コンポーネントとガイドパネルを構築する */
	AHandRangeTestPawn();

	virtual void Tick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ==================== コンポーネント ====================

	/** @brief ガイドパネル配置の基準ルート（マップに配置した位置・向きがそのまま使われる） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HandRangeTest")
	TObjectPtr<USceneComponent> VROrigin;

	/** @brief 可動範囲測定（センサ・橋渡しは正式 Pawn から結び付ける。パラメータは配置インスタンスで調整） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HandRangeTest")
	TObjectPtr<UHandRangeMeasurementComponent> RangeMeasurement;

	/** @brief 世界空間のガイドパネル（Widget は所有 PlayerController から生成して渡す） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HandRangeTest")
	TObjectPtr<UWidgetComponent> GuideWidgetComponent;

	// ==================== 入力（再測定のみ） ====================

	/**
	 * @brief 再測定用アクション。既定で IA_DebugTitleConfirm（A ボタン）を読み込む。
	 * @note マッピングは追加しない。正式 Pawn が追加している入力マッピングを通じて届いたときだけ反応する
	 */
	UPROPERTY(EditDefaultsOnly, Category = "HandRangeTest|Input")
	TObjectPtr<UInputAction> RestartAction;

	// ==================== ガイドパネルの配置（基準ルートのローカル空間） ====================

	/** @brief 基準ルートからパネルまでの前方距離 [cm] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRangeTest|GuidePanel", meta = (ClampMin = "30.0"))
	float PanelDistanceAhead = 150.0f;

	/** @brief パネルの上下オフセット [cm]（正 = 上） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRangeTest|GuidePanel")
	float PanelOffsetUp = -20.0f;

	/** @brief パネルの左右オフセット [cm]（正 = 右） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRangeTest|GuidePanel")
	float PanelOffsetRight = 0.0f;

	/** @brief パネルのワールド倍率（描画寸法 600x300 の 1px あたり [cm]。0.12 で約 72x36cm */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRangeTest|GuidePanel", meta = (ClampMin = "0.01"))
	float PanelWorldScale = 0.12f;

	// ==================== 固定文案（測定モード・子ども向けひらがな） ====================

	/** @brief 信号待ちの待機文案（ArmGuide 既定の待機文と同じ言い回し） */
	FText WaitingSignalText = FText::FromString(TEXT("じゅんび ちゅう"));

	/** @brief 下降中の動作文案（ArmGuide 既定の下降文と同じ言い回し） */
	FText MoveDownText = FText::FromString(TEXT("おろしてね"));

	/** @brief 上昇中の動作文案（ArmGuide 既定の上昇文と同じ言い回し） */
	FText MoveUpText = FText::FromString(TEXT("あげてね"));

	/** @brief 保持中の維持文案（ArmGuide 既定の保持文と同じ言い回し） */
	FText HoldStillText = FText::FromString(TEXT("そのまま まってね"));

	/** @brief 低点探索の最終行: 楽なところまで（どこまで下げるかはプレイヤーが選ぶ） */
	FText ComfortableLowText = FText::FromString(TEXT("らくな とこまで"));

	/** @brief 高点探索の最終行: 楽なところまで（どこまで上げるかはプレイヤーが選ぶ） */
	FText ComfortableHighText = FText::FromString(TEXT("らくな とこまで"));

	/** @brief 低点探索で目盛り下端にいるとき: これ以上下がれないので、上げてから下ろす（2 行で折り返す短文） */
	FText LiftBeforeLowerText = FText::FromString(TEXT("あげて から おろしてね"));

	/** @brief 完了時の最終行: 再測定の案内（折り返さない領域に収める短文） */
	FText RetestText = FText::FromString(TEXT("AかRで さいど"));

	/** @brief 往復ガイドが上端で手を待っているときの最終行（近づく方向と重測定の案内を 1 行で） */
	FText WaitAtTopText = FText::FromString(TEXT("うえへ  A/R"));

	/** @brief 往復ガイドが下端で手を待っているときの最終行（近づく方向と重測定の案内を 1 行で） */
	FText WaitAtBottomText = FText::FromString(TEXT("したへ  A/R"));

private:
	/**
	 * @brief ローカルの PlayerController が所有する正式 Pawn を探し、測定・表示・再測定入力を結び付ける。
	 * @note 見つかるまでは毎フレーム試み、見つかったら 1 回だけ結び付ける（待ち時間中はログを出さない）。
	 */
	void TryBindFormalPawn();

	/**
	 * @brief このテストレベルに限り正式 Pawn の釣り玩法を止める。
	 * @param InFormalPawn 正式 Pawn
	 * @note 状態マシンを空にして Tick を止めるだけ。センサ・橋渡しの経路と生産コンポーネントの設定は変えない
	 */
	void StopFishingGameplay(APawn* InFormalPawn);

	/**
	 * @brief 正式 Pawn の BeginPlay で自動生成された釣り竿（所有者 = 正式 Pawn）をこのレベルだけ非表示にする。
	 * @param InFormalPawn 正式 Pawn
	 */
	void HideOwnedRodActors(APawn* InFormalPawn);

	/**
	 * @brief 正式 Pawn を所有する PlayerController からガイド Widget を生成してパネルへ渡す（同一所有なら作り直さない）。
	 * @param InPlayerController ローカルの PlayerController
	 */
	void SetupGuideWidget(APlayerController* InPlayerController);

	/** @brief 再測定用の入力コンポーネントを作って PlayerController へ積む（同じコントローラなら二重に積まない） */
	void SetupRestartInput(APlayerController* InPlayerController);

	/** @brief 自分で積んだ再測定入力だけを外す（正式 Pawn の入力には触らない） */
	void ReleaseRestartInput();

	/** @brief パネルの位置・姿勢・倍率を設定値から基準ルートへ反映する（法線をルート原点へ向ける） */
	void ApplyPanelTransform() const;

	/** @brief 再測定を開始する。リセット対象が無ければ何もしない（A と R の同時押しで 2 回処理しない） */
	void RestartMeasurement();

	/** @brief A ボタン（IA_DebugTitleConfirm）押下 */
	void HandleRestartAction(const FInputActionInstance& Instance);

	/** @brief キーボード R 押下（共用の入力マッピングを変更せずに再測定できるようにする） */
	UFUNCTION()
	void HandleRestartKey();

	/**
	 * @brief 測定スナップショットをガイド表示の入力へ変換する。
	 * @param InSnapshot 測定コンポーネントのスナップショット
	 * @return 測定モードの表示入力
	 * @note 表示の変換のみ。判定には触れない。保持の導入期（窓の先頭から 0.25 秒）は
	 *       対応する探索フェーズと同じ動作文案のままにする（判定はこの間も続行する）。
	 */
	FArmGuideInput BuildGuideInput(const FHandRangeSnapshot& InSnapshot);

	/** @brief 所有 PlayerController から生成したガイド Widget */
	UPROPERTY(Transient)
	TObjectPtr<UArmGuideWidget> GuideWidget;

	/** @brief 再測定だけを束ねた入力コンポーネント（正式 Pawn の所有する PlayerController へ積む） */
	UPROPERTY(Transient)
	TObjectPtr<UEnhancedInputComponent> RestartInputComponent;

	/** @brief 再測定入力を積んだ PlayerController（二重積み防止と終了時の解除用） */
	TWeakObjectPtr<APlayerController> RestartInputBoundWith;

	/** @brief 正式 Pawn との結び付けが済んだか（1 回だけ行う） */
	bool bObservationBound = false;

	/** @brief 前フレームの測定フェーズ（完了の立ち上がり検出用） */
	EHandRangePhase LastPhase = EHandRangePhase::Idle;

	/** @brief 完了時に 1 回だけ組み立てた結果文案（端点の往復 / 範囲） */
	FText ResultPromptText;

	/** @brief 完了後の往復ガイドが有効か（完了で立ち上げ、重測定の開始で落とす） */
	bool bGuideActive = false;

	/** @brief 往復ガイドの現在位置（測定した [Low, High] と同じ尺度） */
	float GuideTargetPercent = 0.5f;

	/** @brief 往復ガイドの状態（移動中／端で待ち。UpdateArrowGuide へ渡して進める） */
	EFishArrowState GuideArrowState = EFishArrowState::MovingUp;
};

/**
 * @brief 手部可動範囲測定用の GameMode。
 * @note 既定 Pawn は正式の BP_XRPawn（/Game/XRFramework/Blueprints/BP_XRPawn）。生成・所有は
 *       エンジン標準のログイン・所有・PlayerStart の手順に任せる。手・入力・追跡起点の初期化は正式 Blueprint が担うため、
 *       この GameMode では複製も差し替えもしない。
 * @note 運用約束: マップへ配置した AHandRangeTestPawn（観察 Actor）の Auto Possess Player は
 *       Disabled のまま使う（プレイヤーが所有するのは正式 Pawn 1 体だけ）。
 */
UCLASS()
class VRFISHING_API AHandRangeTestGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	/** @brief コンストラクタ。既定 Pawn へ正式の BP_XRPawn を指定する */
	AHandRangeTestGameMode();
};
