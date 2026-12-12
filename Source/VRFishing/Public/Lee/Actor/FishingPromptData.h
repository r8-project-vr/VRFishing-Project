// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "FishingPromptData.generated.h"

/**
 * @brief チュートリアルの表示文案一式。
 * @note すべて FText で、NSLOCTEXT によりローカライズの収集対象になる。実行時にファイルは読まない
 */
USTRUCT(BlueprintType)
struct VRFISHING_API FTutorialPromptTexts
{
	GENERATED_BODY()

	/** @brief 日本語の既定値を設定する */
	FTutorialPromptTexts();

	/** @name 共通 */

	/** @brief 見本の見出し（おてほんを みよう） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText Demo;

	/** @brief 練習開始の見出し（きみの ばん！） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText Practice;

	/** @brief 見本中に右肩へ出すバッジの文字（おてほん） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText DemoBadge;

	/** @brief 練習中に右肩へ出すバッジの文字（きみの ばん） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText PracticeBadge;

	/** @brief 通過の見出し（できた！） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText Passed;

	/** @brief 腕センサーの待機（うでの センサーを たしかめてね。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText ArmDeviceWait;

	/** @brief 自転車の待機（じてんしゃが つながっているか たしかめてね。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText BicycleDeviceWait;

	/** @brief 完了（つりの れんしゅうが おわったよ！） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText Completed;

	/** @brief 再練習の説明（デスクトップ：R キー） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText ReplayDesktop;

	/** @brief 再練習の説明（ヘッドセット：みぎの A ボタン） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Common", meta = (MultiLine = "true"))
	FText ReplayHeadset;

	/** @name 準備 */

	/** @brief 段タイトル */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Ready", meta = (MultiLine = "true"))
	FText ReadyTitle;

	/** @brief 見本の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Ready", meta = (MultiLine = "true"))
	FText ReadyDemo;

	/** @brief 練習の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Ready", meta = (MultiLine = "true"))
	FText ReadyPractice;

	/** @brief 保持中の見出し（{Seconds} が残り秒に置き換わる。省略可） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Ready", meta = (MultiLine = "true"))
	FText ReadyHold;

	/** @brief 保持が途切れたときの見出し */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Ready", meta = (MultiLine = "true"))
	FText ReadyHoldInterrupted;

	/** @brief 通過後の次の段の予告 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Ready", meta = (MultiLine = "true"))
	FText ReadyNext;

	/** @name 上下運動 */

	/** @brief 段タイトル */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownTitle;

	/** @brief 見本の説明（破線＝矢印の動きに合わせる言い方。はせんに あわせて、てを あげて おろすよ。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownDemo;

	/** @brief 練習の説明（はせんに あわせて、てを あげて おろそう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownPractice;

	/** @brief まず下端へ下ろす促し */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownStartLow;

	/** @brief 上昇中の案内（はせんに あわせて、てを あげよう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownRise;

	/** @brief 下降中の案内（はせんに あわせて、てを おろそう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownLower;

	/** @brief 上端で待っているときの案内 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownUpperTarget;

	/** @brief 下端で待っているときの案内 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownLowerTarget;

	/** @brief 矯正カードの見出し（矢印に遅れているとき・先に行っているときで共用。はせんに あわせよう。2026-12-01 追加） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownMatchGuide;

	/** @brief 矯正カードの説明文: 矢印（破線）に遅れているとき（すこし はやく てを うごかそう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownBehindGuide;

	/** @brief 矯正カードの説明文: 矢印（破線）より先に行っているとき（すこし ゆっくり てを うごかそう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownAheadOfGuide;

	/** @brief 通過後の次の段の予告 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|HandUpDown", meta = (MultiLine = "true"))
	FText HandUpDownNext;

	/** @name ペダル */

	/** @brief 段タイトル */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelTitle;

	/** @brief 回転計の下のラベル（はやさ） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelGaugeLabel;

	/** @brief 見本の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelDemo;

	/** @brief 練習の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelPractice;

	/** @brief こぎ始めの促し */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelStart;

	/** @brief 速度を測っている間 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelMeasuring;

	/** @brief 適正に乗ったときの見出し（その はやさで！） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelKeepSpeedTitle;

	/** @brief 適正に乗ったときの説明（もう ひとまわし しよう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelKeepSpeed;

	/** @brief 遅すぎの矯正 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelTooSlow;

	/** @brief 速すぎの矯正 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelTooFast;

	/** @brief 逆回転の矯正 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelReverse;

	/** @brief 止まったとき */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelStopped;

	/** @brief 通過後の次の段の予告 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Reel", meta = (MultiLine = "true"))
	FText ReelNext;

	/** @name つりあげ */

	/** @brief 段タイトル */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Catching", meta = (MultiLine = "true"))
	FText CatchingTitle;

	/** @brief 見本の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Catching", meta = (MultiLine = "true"))
	FText CatchingDemo;

	/** @brief 練習の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Catching", meta = (MultiLine = "true"))
	FText CatchingPractice;

	/** @brief 目標より上に手があるとき（いったん下ろしてから） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Catching", meta = (MultiLine = "true"))
	FText CatchingLowerToStart;
};

/** @brief 手の可動範囲測定で表示する案内文。 */
USTRUCT(BlueprintType)
struct VRFISHING_API FHandRangePromptTexts
{
	GENERATED_BODY()

	FHandRangePromptTexts();

	/** @brief 測定に使う入力がまだ来ていないときの案内。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Preparation", meta = (MultiLine = "true"))
	FText WaitingSignalText;

	/** @brief 低い位置へ動かすときの見出し。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Movement", meta = (MultiLine = "true"))
	FText MoveDownText;

	/** @brief 高い位置へ動かすときの見出し。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Movement", meta = (MultiLine = "true"))
	FText MoveUpText;

	/** @brief 保持中の見出し。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Movement", meta = (MultiLine = "true"))
	FText HoldStillText;

	/** @brief 低い位置へ動かすときの補足。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Movement", meta = (MultiLine = "true"))
	FText ComfortableLowText;

	/** @brief 高い位置へ動かすときの補足。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Movement", meta = (MultiLine = "true"))
	FText ComfortableHighText;

	/** @brief 測定開始時から手が低いときに、一度持ち上げる案内。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Preparation", meta = (MultiLine = "true"))
	FText LiftBeforeLowerText;

	/** @brief 結果表示中の再測定操作の案内。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Result", meta = (MultiLine = "true"))
	FText RetestText;

	/** @brief 結果表示中、上の目印へ動かすときの案内。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Result", meta = (MultiLine = "true"))
	FText WaitAtTopText;

	/** @brief 結果表示中、下の目印へ動かすときの案内。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Result", meta = (MultiLine = "true"))
	FText WaitAtBottomText;

	/** @brief 結果の書式。{Low} は最低点、{High} は最高点、{Range} は幅に置き換わる。三つとも指定する。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement|Result", meta = (MultiLine = "true"))
	FText ResultFormat;

	/** @brief 測定結果を整数表示に整形する。無効な書式は既定値に戻す。 */
	[[nodiscard]] FText FormatResult(float InLowPercentPoints, float InHighPercentPoints, float InRangePercentPoints) const;
};

/** @brief チュートリアルと可動範囲測定が共用する案内文のデータアセット。 */
UCLASS(BlueprintType)
class VRFISHING_API UFishingPromptData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** @brief 共用アセットのオブジェクトパス。 */
	static constexpr TCHAR DefaultAssetPath[] = TEXT("/Game/UI/Tutorial/DA_FishingPrompts.DA_FishingPrompts");

	/** @brief 実行開始時に共用アセットを取得する。見つからない場合は nullptr を返す。 */
	[[nodiscard]] static const UFishingPromptData* GetDefaultPrompts();

	/** @brief チュートリアル用の案内文。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial", meta = (ShowOnlyInnerProperties))
	FTutorialPromptTexts Tutorial;

	/** @brief 可動範囲測定用の案内文。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Measurement", meta = (ShowOnlyInnerProperties))
	FHandRangePromptTexts Measurement;
};
