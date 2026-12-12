// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TutorialPedalTrainerWidget.generated.h"

/**
 * @brief ペダル練習（リール段）の機体アニメを描くだけの装飾 Widget（表示専用）。
 * @note ユーザー確定のプレビュー（Saved/CodexTutorial の RenderPedalTrainerPreview.py machine_shell ＋
 *       RenderPedalTrainerOptions.py の draw_pedal／draw_strap）の「機体のみ」版＝B 案を、ネイティブな
 *       多角形＋線描きで再現する。象牙色の小型ボディ・暗色の表示窓／つまみ／支持脚・地面影、
 *       180 度位相の違う 2 本の楕円投影クランクと暗色ストラップ付きペダル。人物は描かない。
 *
 *       回転はクランク角 1 つの符号だけで駆動し、正転＝画面上側のペダルが右へ動く方向
 *       （原図 crank_point の (cos, sin) × 楕円半径と同一の写像。UMG も Y 下向き正のため向きが一致する）。
 *       塗りは白 Brush への色乗算（FSlateDrawElement::MakeCustomVerts・重心 fan。作図済みポリゴンは
 *       すべて凸形のため fan で正しく埋まる。凹形は作らない）。線は FSlateDrawElement::MakeLines。
 *       エディタ私有モジュールには依存しない。
 *
 *       座標系は「ソース座標」（原図スクリプトの画素座標）を Widget のローカル寸法へ等倍で収めて
 *       中央合わせする。外形の書き順と主な寸法・色は Class Defaults で調整できる。
 *       状態は「回転表示だけ」。速度の鮮度判断（入力停止から何秒で止めるか）は呼び出し側
 *       （チュートリアル GameMode）が行い、この Widget は渡された値を平滑化して角度へ積算するだけ。
 *       ゲーム判定には非接触。
 */
UCLASS(Blueprintable)
class VRFISHING_API UTutorialPedalTrainerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @brief コンストラクタ。追加の参照読み込みはない（描画はすべてベクタ） */
	UTutorialPedalTrainerWidget(const FObjectInitializer& ObjectInitializer);

protected:
	/** @brief 初期化。自前描画の器として空のルートキャンバスだけ用意する（根が無いと描画されないため） */
	virtual void NativeOnInitialized() override;

	/**
	 * @brief Slate ウィジェットの再構築。エディタの預覧では NativeOnInitialized が呼ばれないため、
	 *        Super が根を読む前に根が無ければここで作る（冪等。ゲーム中は構築済みで何もしない）
	 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** @brief 自前描画。機体（背面ペダル → 機体 → 手前ペダル）の順に、層を進めながら前後関係を固定して描く */
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/** @brief 根（子を持たないキャンバス）が無ければ作る。NativeOnInitialized と RebuildWidget の両方から呼ぶ（冪等） */
	void EnsureRootCanvas();

public:
	// ==================== 表示 I/F（チュートリアル パネル 専用・純表示） ====================

	/**
	 * @brief 回転の入力値を渡す（毎フレーム呼んでよい）。
	 * @param InRPM 表示する回転速度 [RPM]（実測値か見本値。負は 0 へ丸める）
	 * @param bInForward true=正転（画面上側のペダルが右へ）。false は逆回転（実機の逆こぎ表示用）
	 * @param bInActive 入力が新しいか。false の間は目標速度 0 へ減衰させる
	 *        （待機・静止・古いデータを見かけ上動かし続けないための門。減速までの秒数は呼び出し側が決める）
	 */
	void SetRotationInput(float InRPM, bool bInForward, bool bInActive);

	/** @brief 回転表示を即時停止へ戻す（角度＝姿勢はその場で止める。デバイス待機・段の切替・やり直し用） */
	void ResetRotation();

	/** @brief 表示回転を 1 フレーム分だけ進める（GameMode の Tick から毎フレーム呼ぶ） */
	void AdvanceAnimation(float InDeltaTime);

private:
	/** @brief 目標の表示速度 [RPM]（SetRotationInput が書く。Active=false のときは実質 0） */
	float TargetDisplayRPM = 0.0f;

	/** @brief 目標の回転方向（true=正転） */
	bool bTargetForward = true;

	/** @brief 入力が新しいか（false の間は減衰へ向かわせる） */
	bool bTargetActive = false;

	/** @brief 平滑化済みの表示速度 [RPM]（符号付き。正=正転。角度はこれで積算する） */
	double DisplaySignedRPM = 0.0;

	/** @brief クランク角 [rad]（正転で増える。上側のペダルが右へ動く方向が正） */
	double CrankAngleRad = 0.0;

	// ==================== 寸法（ソース座標＝原図スクリプトの画素座標系） ====================

public:
	/** @brief 手前側ハブの位置（視者の近い軸。180 度位相の違う 2 本のクランクの片方の回転中心） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	FVector2D NearHubSourcePosition = FVector2D(360.0f, 341.0f);

	/** @brief 奥側ハブの位置（機体ボディの縁の下に根元が隠れる軸） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	FVector2D FarHubSourcePosition = FVector2D(408.0f, 315.0f);

	/** @brief クランクの楕円投影半径 [ソース px]（横＝画面左右方向・縦＝奥行き方向のつぶれ） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	FVector2D CrankEllipticRadius = FVector2D(74.0f, 49.0f);

	/** @brief ペダル本体の寸法 [ソース px]（原図の角丸枠の外寸） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	FVector2D PedalSize = FVector2D(73.0f, 14.0f);

	/** @brief ペダル本体の中心の、クランク先端点からのずれ [ソース px]（原図は先端点より少し右下） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	FVector2D PedalCenterOffset = FVector2D(0.5f, 3.0f);

	/** @brief ペダル本体の角の切り落とし量 [ソース px]（0 で四角） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape", meta = (ClampMin = "0.0"))
	float PedalCornerTrim = 5.0f;

	/** @brief ペダル本体の輪郭の線幅 [ソース px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape", meta = (ClampMin = "0.0"))
	float PedalOutlineThickness = 2.0f;

	/** @brief 手前クランク腕の線幅 [ソース px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape", meta = (ClampMin = "1.0"))
	float NearCrankThickness = 10.0f;

	/** @brief 奥クランク腕の線幅 [ソース px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape", meta = (ClampMin = "1.0"))
	float FarCrankThickness = 8.0f;

	/** @brief ストラップ（足固定帯）の楕円弧の中心の、ペダル先端点からのずれ [ソース px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	FVector2D StrapCenterOffset = FVector2D(4.5f, -8.0f);

	/** @brief ストラップの楕円弧の半径 [ソース px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	FVector2D StrapEllipticRadius = FVector2D(15.5f, 20.0f);

	/** @brief ストラップの弧の始角 [度]（0=右・時計回り正。原図 186） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	float StrapStartAngleDeg = 186.0f;

	/** @brief ストラップの弧の終角 [度]（原図 353） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	float StrapEndAngleDeg = 353.0f;

	/** @brief 手前ストラップの線幅 [ソース px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape", meta = (ClampMin = "1.0"))
	float NearStrapThickness = 7.0f;

	/** @brief 奥ストラップの線幅 [ソース px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape", meta = (ClampMin = "1.0"))
	float FarStrapThickness = 6.0f;

	/** @brief 手前ハブの上蓋（クランクの根元を隠す小円）の楕円半径 [ソース px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape")
	FVector2D HubCapEllipticRadius = FVector2D(8.0f, 7.0f);

	/** @brief 手前ハブ上蓋の輪郭の線幅 [ソース px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Shape", meta = (ClampMin = "0.0"))
	float HubCapOutlineThickness = 2.0f;

	// ==================== 動き ====================

	/** @brief 表示速度を目標へ寄せる割合 [1/秒]（大きいほど追従が速い。停止へも同じ値で減衰する） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Motion", meta = (ClampMin = "0.1", ClampMax = "60.0"))
	float RpmSmoothingRate = 10.0f;

	// ==================== 配色（線形色・原図スクリプトのパレットと同じ） ====================

	/** @brief 地面影の色（原図 #102c2e） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor GroundShadowColor = FLinearColor(0.0052f, 0.0252f, 0.0273f, 1.0f);

	/** @brief 支持脚の色（奥側・原図 #142e33） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor SupportLegFarColor = FLinearColor(0.0070f, 0.0273f, 0.0331f, 1.0f);

	/** @brief 支持脚の色（手前側・原図 #21393d） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor SupportLegNearColor = FLinearColor(0.0152f, 0.0409f, 0.0466f, 1.0f);

	/** @brief 支持脚の接地面（奥側・原図 #2d4549） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor SupportFootFarColor = FLinearColor(0.0263f, 0.0595f, 0.0666f, 1.0f);

	/** @brief 支持脚の接地面（手前側・原図 #35494d） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor SupportFootNearColor = FLinearColor(0.0356f, 0.0666f, 0.0742f, 1.0f);

	/** @brief 機体ボディの縁（側面の濃色・原図 #738f8b） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor BodyEdgeColor = FLinearColor(0.1715f, 0.2747f, 0.2582f, 1.0f);

	/** @brief 機体ボディの正面（象牙色・原図 #dce4d8） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor BodyFaceColor = FLinearColor(0.7157f, 0.7758f, 0.6868f, 1.0f);

	/** @brief 表示窓（暗色の面・原図 #223b3d） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor ConsoleColor = FLinearColor(0.0160f, 0.0438f, 0.0466f, 1.0f);

	/** @brief 表示窓の上部の縁取り（原図 #3b5453） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor ConsoleHighlightColor = FLinearColor(0.0438f, 0.0887f, 0.0865f, 1.0f);

	/** @brief 表示窓の小窓（黄緑の差し色・原図 #738f69） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor ConsoleAccentColor = FLinearColor(0.1715f, 0.2747f, 0.1413f, 1.0f);

	/** @brief 小窓の光の線（原図 #b7d39c） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor ConsoleAccentLineColor = FLinearColor(0.4734f, 0.6515f, 0.3324f, 1.0f);

	/** @brief 表示窓の LED ドット（原図 #f5c579） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor ConsoleLedColor = FLinearColor(0.9130f, 0.5584f, 0.1912f, 1.0f);

	/** @brief ボディの飾り弧の色（原図 #a9bab0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor BodyStripeColor = FLinearColor(0.3966f, 0.4910f, 0.4341f, 1.0f);

	/** @brief つまみの外側（原図 #758f8a） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor KnobOuterColor = FLinearColor(0.1779f, 0.2747f, 0.2542f, 1.0f);

	/** @brief つまみの内側（暗色・原図 #283d3f） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor KnobInnerColor = FLinearColor(0.0212f, 0.0466f, 0.0498f, 1.0f);

	/** @brief つまみの輪郭（原図 #536c68） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor KnobOutlineColor = FLinearColor(0.0865f, 0.1500f, 0.1384f, 1.0f);

	/** @brief つまみの光の線（原図 #93a8a0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor KnobHighlightColor = FLinearColor(0.2919f, 0.3915f, 0.3516f, 1.0f);

	/** @brief 機体側ハブの外側（原図 #a1b4aa） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor HubOuterColor = FLinearColor(0.3565f, 0.4565f, 0.4020f, 1.0f);

	/** @brief 機体側ハブの内側（暗色・原図 #324d4e） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor HubInnerColor = FLinearColor(0.0319f, 0.0742f, 0.0762f, 1.0f);

	/** @brief 機体側ハブの輪郭（原図 #577473） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor HubOutlineColor = FLinearColor(0.0954f, 0.1747f, 0.1715f, 1.0f);

	/** @brief 手前ハブの上蓋（原図 #9bb4ac） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor HubCapColor = FLinearColor(0.3277f, 0.4565f, 0.4125f, 1.0f);

	/** @brief 手前ハブの上蓋の輪郭（原図 #32484a） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor HubCapOutlineColor = FLinearColor(0.0319f, 0.0648f, 0.0685f, 1.0f);

	/** @brief クランク腕の色（手前側・原図 #7e9b92） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor NearCrankColor = FLinearColor(0.2086f, 0.3277f, 0.2873f, 1.0f);

	/** @brief クランク腕の色（奥側・原図 #50716f） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor FarCrankColor = FLinearColor(0.0802f, 0.1650f, 0.1590f, 1.0f);

	/** @brief ペダル本体の色（手前側・暗色・原図 #193235） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor NearPedalColor = FLinearColor(0.0097f, 0.0319f, 0.0356f, 1.0f);

	/** @brief ペダル本体の色（奥側・やや明るい・原図 #294548） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor FarPedalColor = FLinearColor(0.0222f, 0.0595f, 0.0648f, 1.0f);

	/** @brief ペダル本体の輪郭（原図 #6c8980） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor PedalOutlineColor = FLinearColor(0.1500f, 0.2502f, 0.2158f, 1.0f);

	/** @brief ペダルの踏み面の線（原図 #a3aca2） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor PedalTreadLineColor = FLinearColor(0.3662f, 0.4125f, 0.3613f, 1.0f);

	/** @brief ペダル先端の反射板ドット（原図 #e5ba73） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor PedalReflectorColor = FLinearColor(0.7834f, 0.4910f, 0.1715f, 1.0f);

	/** @brief ストラップの色（手前側・暗色・原図 #2d4140） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor NearStrapColor = FLinearColor(0.0263f, 0.0529f, 0.0513f, 1.0f);

	/** @brief ストラップの色（奥側・原図 #415753） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Pedal|Color")
	FLinearColor FarStrapColor = FLinearColor(0.0529f, 0.0954f, 0.0865f, 1.0f);
};
