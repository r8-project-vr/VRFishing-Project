// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "FishingTutorialPanelWidget.generated.h"

class UArmGuideWidget;
class UBorder;
class UCanvasPanel;
class UImage;
class UPanelWidget;
class URpmGaugeWidget;
class USizeBox;
class UTextBlock;
class UVerticalBox;
class UTutorialPedalTrainerWidget;

/**
 * @brief プロンプトカードの見出しの色分け（表示専用・判定には関与しない）。
 * @note 各色は本 Widget の Blueprint 既定値（Tutorial|Color）で調整できる
 */
UENUM(BlueprintType)
enum class ETutorialPromptTone : uint8
{
	Neutral		UMETA(DisplayName = "通常"),
	Practice	UMETA(DisplayName = "練習開始"),
	Good		UMETA(DisplayName = "達成"),
	Nudge		UMETA(DisplayName = "促し"),
	Warn		UMETA(DisplayName = "注意"),
	Device		UMETA(DisplayName = "装置確認")
};

/**
 * @brief 手先の軌道弧を描くだけの装飾 Widget（表示専用）。
 * @note UMG に弧のプリミティブが無いため自前描画する。状態は持たず、親（チュートリアルパネル）が
 *       SetArc / SetStyle で合わせ込んだ値を NativePaint で読むだけ。ゲーム判定には非接触
 */
UCLASS()
class VRFISHING_API UTutorialGuideTrackWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** @brief 初期化。自前描画の器として空のルートキャンバスだけ用意する（根が無いと描画されないため） */
	virtual void NativeOnInitialized() override;

	/**
	 * @brief Slate ウィジェットの再構築。エディタの預覧では NativeOnInitialized が呼ばれないため、
	 *        Super が根を読む前に根が無ければここで作る（冪等。ゲーム中は構築済みで何もしない）
	 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** @brief 自前描画。回転軸のまわりに手先の軌道弧を一本の折れ線で描く */
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

public:
	/**
	 * @brief 描く弧を設定する（親 Widget のローカル座標）。
	 * @param InPivot 回転軸の位置
	 * @param InRadius 回転軸から手先までの距離 [px]（0 以下なら描かない）
	 * @param InStartAngleDeg 始点の描画角（度・0=真上・時計回り正）
	 * @param InEndAngleDeg 終点の描画角
	 */
	void SetArc(const FVector2D& InPivot, float InRadius, float InStartAngleDeg, float InEndAngleDeg);

	/** @brief 弧の色と線幅を設定する */
	void SetStyle(const FLinearColor& InColor, float InThickness);

private:
	/** @brief 根（子を持たないキャンバス）が無ければ作る。NativeOnInitialized と RebuildWidget の両方から呼ぶ（冪等） */
	void EnsureRootCanvas();

	/** @brief 回転軸のローカル座標 */
	FVector2D ArcPivot = FVector2D::ZeroVector;

	/** @brief 弧の半径 [px]（0 以下なら描かない） */
	float ArcRadius = 0.0f;

	/** @brief 始点の描画角（度） */
	float ArcStartAngleDeg = 0.0f;

	/** @brief 終点の描画角（度） */
	float ArcEndAngleDeg = 0.0f;

	/** @brief 弧の色 */
	FLinearColor ArcColor = FLinearColor::Transparent;

	/** @brief 弧の線幅 [px] */
	float ArcThickness = 3.0f;
};

/**
 * @brief 方向矢印（上／下）を塗りつぶしで描くだけの装飾 Widget（表示専用）。
 * @note プレビュー確定の「角丸実心」形状を 32 単位の下書き座標（9 頂点）で持つ。各角は両辺から
 *       CornerRoundness の割合で切り取った二次ベジェ（5 分割の折れ線近似）で丸め、白 Brush への
 *       色乗算（FSlateDrawElement::MakeCustomVerts。形状内部の中心 1 点から外周への扇形索引）で
 *       塗る。形状の高さは外接矩形の短辺 × BoxFillRatio（44 px 箱で約 80%＝徽章直径の約 60%）で、
 *       外接矩形の幾何中心に合わせる。下向きは同じ形状の縦の鏡像（Y の符号反転）。フォントに
 *       依存しないため徽章の幾何中心へ正確に重なる。状態は持たず、親（チュートリアルパネル）が
 *       SetStyle／SetPointUp で合わせ込んだ値を NativePaint で読むだけ。ゲーム判定には非接触
 */
UCLASS()
class VRFISHING_API UTutorialArrowGlyphWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** @brief 初期化。自前描画の器として空のルートキャンバスだけ用意する（根が無いと描画されないため） */
	virtual void NativeOnInitialized() override;

	/**
	 * @brief Slate ウィジェットの再構築。エディタの預覧では NativeOnInitialized が呼ばれないため、
	 *        Super が根を読む前に根が無ければここで作る（冪等。ゲーム中は構築済みで何もしない）
	 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** @brief 自前描画。角丸の実心矢印を外接矩形の幾何中心に描く */
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

public:
	/** @brief 矢印の向きを設定する（true=上向き。false は同じ形状の縦の鏡像＝下向き） */
	void SetPointUp(bool bInPointUp);

	/** @brief 矢印の色と角の丸みを設定する */
	void SetStyle(const FLinearColor& InColor, float InCornerRoundness);

private:
	/** @brief 根（子を持たないキャンバス）が無ければ作る。NativeOnInitialized と RebuildWidget の両方から呼ぶ（冪等） */
	void EnsureRootCanvas();

	/** @brief 上向きか（false は下向き） */
	bool bPointUp = true;

	/** @brief 矢印の色（白 Brush への色乗算） */
	FLinearColor GlyphColor = FLinearColor::White;

	/** @brief 角の丸み（両辺から切り取る割合。0 で角が尖る） */
	float CornerRoundness = 0.17f;

	/** @brief 形状の高さが外接矩形の短辺に占める割合（0.8＝44 px 箱で約 35 px・徽章直径の約 60%） */
	float BoxFillRatio = 0.8f;
};

/**
 * @brief デザイナー預覧用の表示サンプル（Tutorial|Preview）。ゲームの進行には関与しない（2026-12-02 追加）。
 * @note WBP デザイナーとレベルビューポートの預覧インスタンスだけで適用される（IsDesignTime または
 *       非ゲームワールド）。ゲーム中はこの値を読まない。 ApplyPreviewSample はデバッグ預覧用に公開するが、
 *       GameMode は呼ばない（GameMode の表示指定が常に優先される）
 */
UENUM(BlueprintType)
enum class ETutorialPanelPreview : uint8
{
	None			UMETA(DisplayName = "なし"),
	ReadyDemo		UMETA(DisplayName = "準備・見本"),
	ReadyPractice	UMETA(DisplayName = "準備・練習"),
	HandUpDownDemo	UMETA(DisplayName = "上下・見本"),
	HandUpDownNudge	UMETA(DisplayName = "上下・矯正"),
	ReelDemo		UMETA(DisplayName = "リール・見本"),
	ReelPassed		UMETA(DisplayName = "リール・通過"),
	CatchingPractice UMETA(DisplayName = "つりあげ・練習"),
	DeviceWait		UMETA(DisplayName = "装置待機")
};

/**
 * @brief チュートリアル用の世界空間パネル Widget（表示専用・2026-12-01 再構築）。
 * @note 正式 HUD（WBP_TestFishAttrationUI）は埋め込まない。腕・回転計・ペダル機体・背景・テキスト・
 *       プロンプトカード・装飾円点をそれぞれ独立したコントロールとして WidgetTree を自己構築し、
 *       画面中央へ拡大して並べる。腕は既存 UArmGuideWidget（原図 T_ArmOriginal・本編と同一の回転写像）
 *       を埋め込み、回転計は既存 URpmGaugeWidget（WBP_RpmGauge）をそのまま配置し、
 *       ペダル機体は専用の UTutorialPedalTrainerWidget（ベクタ自前描画・回転は入力値の純表示）を配置する
 *       （2026-12-01 ペダル機体追加。リール段だけ出し、機体を左・回転計を右へ並べる）。
 *
 *       【Designer レイアウト（2026-12-02 追加）】子 Blueprint がデザイナーでルートを持つときは
 *       WidgetTree を作り直さず、コントロール名（BindWidgetOptional・すべて任意）で結び付けて状態・
 *       文案・アニメ・動的部品だけを駆動する。通常コントロール（背景・舞台・タイトル・カード・バッジ・
 *       ラベル）の位置・寸法・フォント・通常色には触らない。腕ガイド・軌道弧・目標線・端マーカー・
 *       方向矢印・回転計の面部は C++ が生成し、名前付きキャンバス（Panel_ArmSpace／Panel_GaugeSpace）へ
 *       DesignSize 比率で配置する。ルートが無いネイティブクラスのまま使うときは従来の自己構築に戻る
 *
 *       表示の指定はすべて GameMode が「状態が変わったとき」だけ行う。カードの出現アニメと円点の
 *       散開は AdvanceAnimation で GameMode の Tick から進める（世界空間 Widget の Slate Tick に
 *       依存しない）。Slate 側の Tick（NativeTick）は描画寸法の変化検出と、方向矢印バッジの軽押し
 *       （出て戻るだけの短い動き。2026-12-01 追加）を進めるだけに使う。
 *
 *       寸法・配色・文字サイズ・アニメ時間は設計寸法 1280x720 基準の Blueprint 既定値で、実際の描画
 *       寸法に合わせて等倍率で拡縮する。調整は子 Blueprint の Class Defaults で行い、その子を
 *       GameMode の PanelWidgetClass へ指定する。
 */
UCLASS(BlueprintType, Blueprintable)
class VRFISHING_API UFishingTutorialPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @brief コンストラクタ。回転計の既定クラス（/Game/UI/WBP_RpmGauge）を硬参照で読み込む */
	UFishingTutorialPanelWidget(const FObjectInitializer& ObjectInitializer);

protected:
	/** @brief 初期化。子 Blueprint のルートがあれば Designer 結び付け、無ければ WidgetTree を自己構築して設計寸法で初期レイアウトを決める */
	virtual void NativeOnInitialized() override;

	/**
	 * @brief 構築前処理。Designer 結び付けを確定させ、エディタの預覧インスタンスなら表示サンプルを出す
	 * @note エディタ（WBP デザイナー・レベルビューポート）では NativeOnInitialized が呼ばれないため、
	 *       Designer 結び付けはここからも行う。実行時は NativeOnInitialized の後に 1 回呼ばれるだけ（再結び付けはしない）
	 */
	virtual void NativePreConstruct() override;

	/** @brief 終了処理。エディタ預覧用の Ticker 登録を外す */
	virtual void NativeDestruct() override;

	/** @brief 毎フレーム処理。描画寸法の変化を見てレイアウトをやり直し、方向矢印バッジの軽押しを進める（カードと円点のアニメはここでは進めない） */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

public:
	// ==================== 表示 I/F（チュートリアル GameMode 専用・純表示） ====================

	/** @brief 出現アニメと円点の散開を 1 フレーム分だけ進める（GameMode の Tick から毎フレーム呼ぶ） */
	void AdvanceAnimation(float InDeltaTime);

	/** @brief 上部の段タイトルを設定する（空なら非表示） */
	void SetStageTitle(const FText& InText);

	/** @brief 腕のステージ（腕・目標・案内矢印）を出す／消す */
	void ShowArmStage(bool bInShow);

	/** @brief 回転計のステージを出す／消す */
	void ShowGaugeStage(bool bInShow);

	/**
	 * @brief 腕の表示を更新する（実線＝手、破線＝目標）。
	 * @param InHandPercent 手の高さ（0.0〜1.0）
	 * @param bInHandValid 手位置が有効か（false の間は腕を出さない）
	 * @param InTargetPercent 目標の高さ（0.0〜1.0）
	 * @param bInTargetValid 目標を出すか
	 */
	void SetArmDisplay(float InHandPercent, bool bInHandValid, float InTargetPercent, bool bInTargetValid);

	/**
	 * @brief 目標線（腕の先端が越えるべき線）を指定の高さへ出す／消す。
	 * @param bInVisible 表示するか
	 * @param InPercent 線の高さ（0.0〜1.0。腕の先端位置に合わせる）
	 */
	void SetTargetLine(bool bInVisible, float InPercent);

	/** @brief 上下の端マーカーを出す／消す */
	void SetEndMarkers(bool bInVisible);

	/**
	 * @brief 方向矢印バッジを更新する。
	 * @param bInShow 表示するか
	 * @param bInPointUp true=上向き／false=下向き
	 */
	void SetDirectionArrow(bool bInShow, bool bInPointUp);

	/**
	 * @brief 方向矢印バッジ（円と矢印）を案内の動く向きへ一度だけ軽く押して元へ戻す（2026-12-01 追加）。
	 * @param bInUpward true=上へ押す（矢印が上へ動いている間）／false=下へ押す
	 * @note 上下練習で手が矢印（破線）に遅れている・先に行っている状態に入った（または入れ替わった）瞬間に
	 *       GameMode が呼ぶ。動きは描画上の平行移動だけのため、バッジの基準位置と円・矢印の中心は変わらない。
	 *       動いている最中に呼ばれたら最初からやり直す。量と秒数は GuideNudgePixels／GuideNudgeSeconds で調整する
	 */
	void PlayGuideNudge(bool bInUpward);

	/** @brief 軽押しを中断して方向矢印バッジをすぐ元位置へ戻す（位置関係が揃った・待ち状態・サンプル途切れ・待機・通過・段の切替。動いていない間は何もしない） */
	void CancelGuideNudge();

	/**
	 * @brief 回転計の針を見本の値へ動かす（実 RPM より優先）。
	 * @param InRPM 針の目標値 [RPM]
	 * @param bInActive 有効表示か（false は 0 へ戻す）
	 */
	void SetGaugeDisplayValue(float InRPM, bool bInActive);

	/** @brief 回転計を実 RPM（OnRPMCalculated）への追従へ戻す（練習の開始時に呼ぶ） */
	void UseRealGaugeInput();

	/**
	 * @brief 回転計が帯と針の色を描くための閾値を指定する（実判定が使う値と同じものを渡すこと）。
	 * @param InMinRPM 遅すぎ閾値
	 * @param InMaxRPM 速すぎ閾値
	 * @note 値が前回と同じなら何もしない（毎フレーム呼んでよい）
	 */
	void SetGaugeThresholds(float InMinRPM, float InMaxRPM);

	/** @brief 針を 0 へ戻す（練習のやり直しで測定基線をリセットするとき） */
	void ResetGaugeNeedle();

	/**
	 * @brief ペダル機体の回転入力を渡す（純表示。実測値／見本値とその鮮度を GameMode が決めて渡す）。
	 * @param InRPM 表示する回転速度 [RPM]
	 * @param bInForward true=正転（画面上側のペダルが右へ）。false は逆回転表示
	 * @param bInActive 入力が新しいか（false は減衰停止へ向かわせる）
	 */
	void SetPedalRotationInput(float InRPM, bool bInForward, bool bInActive);

	/** @brief ペダル機体の回転表示を即時停止へ戻す（デバイス待機・段の切替・練習のやり直し用） */
	void ResetPedalRotation();

	/** @brief 連続達成ドット（0〜2 個）を点灯する */
	void SetStreakDots(int32 InLitCount);

	/** @brief 回転計の下のラベル（例:「はやさ」）を設定する（空なら非表示） */
	void SetGaugeLabel(const FText& InText);

	/**
	 * @brief 右肩の示範／練習モードバッジ（丸角ラベル）を出す／切り替える。
	 * @param bInShow 表示するか（false は隠す。段の通過後・完成ページ用）
	 * @param bInDemo true=見本バッジ（柔らかい暖色地）／false=練習バッジ（柔らかい薄緑地）
	 * @param InText バッジの文字（GameMode の文案 FText から渡す）
	 * @note 表示状態とモードを覚えており、レイアウトやフォントの作り直し（描画寸法の変化）でも
	 *       現在の色・文字を復元する
	 */
	void SetModeBadge(bool bInShow, bool bInDemo, const FText& InText);

	/** @brief モードバッジを隠す（段の通過後・完成ページ用。現在のモードは覚えたままにする） */
	void HideModeBadge();

	/**
	 * @brief プロンプトカードを表示する（同じカード識別子の間は出現アニメを再生しない）。
	 * @param InCardKey カードの識別子。変わったときだけ出現アニメを最初から再生する
	 * @param InHeadline 見出し（色はトーンで決まる）
	 * @param InSubtitle 説明文
	 * @param InTone 見出しの色分け
	 * @param bInTriggerBurst カードの出現時に円点を散開させるか（練習開始・通過など）
	 * @note 残り時間などの同じカード内の文字更新ではキーを変えないこと
	 */
	void SetPromptCard(const FString& InCardKey, const FText& InHeadline, const FText& InSubtitle, ETutorialPromptTone InTone, bool bInTriggerBurst);

	/** @brief プロンプトカードを隠す */
	void HidePromptCard();

	/**
	 * @brief 描画寸法を指定してレイアウトをやり直す（GameMode が生成直後に DrawSize で呼ぶ）。
	 * @param InLocalSize Widget のローカル描画寸法 [px]。前回と同じなら何もしない
	 * @note Designer 結び付けのときは通常コントロールに触れず、動的部品の倍率計算の基準寸法として使うだけ
	 */
	void ApplyLayout(const FVector2D& InLocalSize);

	/** @brief 子 Blueprint のデザイナーレイアウトに結び付いているか（false＝ネイティブ自己構築） */
	bool IsDesignerLayout() const { return bDesignerLayout; }

	/**
	 * @brief 表示サンプルを適用する（デバッグ・デザイナー預覧用の純表示）。
	 * @param InSample 適用するサンプル（None は何も出さない姿に戻す）
	 * @note GameMode の進行には関与しない。デザイナーでは PreviewMode の値がここへ渡される
	 */
	UFUNCTION(BlueprintCallable, Category = "Tutorial|Preview")
	void ApplyPreviewSample(ETutorialPanelPreview InSample);

protected:
	/** @brief WidgetTree の構築（OnInitialized から 1 回だけ） */
	void BuildWidgetTree();

	// ==================== Designer 結び付け（子 Blueprint のルートがあるとき） ====================

	/** @brief Designer のコントロールを結び付け、動的部品を名前付きキャンバスへ生成して通常コントロールの可視状態を覚える（1 回だけ。木が差し替わったらやり直す） */
	void EnsureDesignerComponents();

	/** @brief 生成済みの動的部品が今も WidgetTree のコンテナへ繋がっているか（デザイナーの再構築で木が差し替わったら false） */
	bool AreDesignerComponentsAttached() const;

	/** @brief Designer の動的部品を配置し直す（腕スペースの実寸から倍率を求める。実寸が取れない間は描画寸法で代用する） */
	void UpdateDesignerDynamicLayout();

	/** @brief 動的部品をキャンバスへ「全面」で載せる（Designer 結び付け専用。既に親があれば何もしない） */
	static void AddDynamicFillChild(UCanvasPanel* InCanvas, UWidget* InChild, int32 InZOrder);

	/**
	 * @brief パネルへ載せた子の Slot が OverlaySlot なら全面（Fill／Fill・余白 0）にする
	 * @param InChild 載せた子（Slot が OverlaySlot でなければ何もしない。Border／SizeBox は子を既定で全面に広げるため対象外）
	 * @note UOverlaySlot は既定で Left／Top のため、子を持たない空キャンバスの自前描画 Widget が零寸法に割り当てられて
	 *       描画されない（2026-12-03 追加。Panel_PedalSpace を Overlay にしたときの踏板機体）
	 */
	static void FillOverlaySlot(UWidget* InChild);

	/** @brief エディタの預覧文脈か（WBP デザイナー＝ワールド無し、またはレベルエディタ＝非ゲームワールド）。ゲーム中は必ず false */
	bool IsEditorPreviewContext() const;

	/** @brief 散開する円点が Designer の通常コントロールか（なら Slot を動かさず RenderTranslation だけ使う） */
	bool IsDesignerOwnedSparkDots() const;

#if WITH_EDITOR
	/** @brief デザイナーでは NativeTick が走らないため、コア Ticker で動的部品の配置とサンプルの切替を追従させる（二重登録しない） */
	void StartDesignTimeTicker();

	/** @brief デザイナー用 Ticker の 1 回分。ゲームワールドになったら登録を解除する */
	bool TickDesignTimeLayout(float InDeltaTime);
#endif

	/** @brief すべての文字コントロールへフォント（太字＋同色の細い縁）を適用する */
	void ApplyTextStyles();

	/** @brief 回転計へ拡大表示用のスタイルを反映する（bApplyGaugeStyle が false なら何もしない） */
	void ApplyGaugeStyle();

	/** @brief 腕の埋め込みレイアウトを反映し、腕の先端位置からマーカー・軌道弧・目標線を再配置する */
	void ApplyArmLayout();

	/**
	 * @brief キャンバス上のコントロールを「中心点＋寸法」で置く。
	 * @param InWidget 対象（ルートキャンバス直下であること）
	 * @param InCenter 中心位置 [px]（ローカル座標）
	 * @param InSize 寸法 [px]
	 * @param InZOrder 描画順
	 */
	void PlaceAtCenter(UWidget* InWidget, const FVector2D& InCenter, const FVector2D& InSize, int32 InZOrder) const;

	/** @brief 表示 I/F から動的部品を出し入れする（Designer 結び付けの通常コントロールは元の可視性へ戻す。それ以外は HitTestInvisible／Collapsed） */
	void SetDynamicVisible(UWidget* InWidget, bool bInVisible);

	/**
	 * @brief 文字コントロールへフォント・色・中央揃えを適用する。
	 * @param InText 対象
	 * @param InFontSize フォントサイズ [px]（設計寸法基準・適用倍率を掛ける）
	 * @param InColor 文字色（縁の色も同色にする）
	 */
	void SetupTextStyle(UTextBlock* InText, float InFontSize, const FLinearColor& InColor) const;

	/** @brief トーンから見出しの色を求める */
	FLinearColor ResolveToneColor(ETutorialPromptTone InTone) const;

	/** @brief 現在のバッジモードの地色を返す（見本＝柔らかい暖色／練習＝柔らかい薄緑） */
	FLinearColor ResolveModeBadgeBackgroundColor() const;

	/** @brief 現在のバッジモードの文字色を返す（地色より十分に濃い色） */
	FLinearColor ResolveModeBadgeTextColor() const;

	/** @brief 円点の散開を開始する */
	void TriggerDotBurst();

	/** @brief 方向矢印バッジの軽押しを 1 フレーム分だけ進める（NativeTick から呼ぶ。戻り切ったら自動で止まる） */
	void UpdateGuideNudge(float InDeltaTime);

	/** @brief 軽押しの現在の量 [px] を円と矢印へ同じ値で掛ける（前回と同じ値なら何もしない） */
	void ApplyGuideNudgeOffset(float InPixels);

	// ==================== Designer 結び付け（子 WBP のコントロール名・すべて任意） ====================
	// ルートを持つ子 Blueprint のときだけ結び付く。位置・寸法・フォント・通常色は C++ から触らない。
	// 結び付き先の無い部品はネイティブ回帰と同じ自己構築になく、動的部品は名前付きキャンバス（またはルートキャンバス）へ生成する

	/** @brief 段タイトル（TextBlock）。文案と表示切替だけ C++ が行う */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_StageTitle = nullptr;

	/** @brief 腕ステージ（腕・目標・案内矢印の領域）の器。任意の Widget。ステージごとに出し入れする */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Panel_ArmStage = nullptr;

	/** @brief 回転計ステージ（回転計・機体・連続達成ドットの領域）の器。任意の Widget。ステージごとに出し入れする */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Panel_GaugeStage = nullptr;

	/**
	 * @brief 腕の動的部品（腕ガイド・軌道弧・目標線・端マーカー・方向矢印バッジ）を C++ が生成・配置するキャンバス
	 * @note DesignSize（既定 1280x720）と同じ比率の全面キャンバス推奨。チュートリアル|Layout の px 値を
	 *       「このキャンバスの実寸 ÷ DesignSize」の等倍率で配置する。無ければルートが CanvasPanel のときルートへ、
	 *       それ以外では腕の動的部品を省く（警告ログ 1 回）
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> Panel_ArmSpace = nullptr;

	/**
	 * @brief 回転計グループ（面部の円・回転計）を C++ が生成する正方形キャンバス
	 * @note 一辺＝GaugeBoxSize 相当。面部の中心は GaugeCenterRatio の位置（針の軸）へ合わす。連続達成ドットと
	 *       ラベルは通常コントロール（Image_StreakDotA/B・Text_GaugeLabel）なのでデザイナーで自由に置ける
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> Panel_GaugeSpace = nullptr;

	/** @brief ペダル機体を C++ が生成して全面に広げる器（Overlay／Border／SizeBox など子を全面に広げるパネル。CanvasPanel でも可） */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> Panel_PedalSpace = nullptr;

	/** @brief 連続達成ドット 1（Image）。位置はデザイナー、点灯色だけ C++ が切替える */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_StreakDotA = nullptr;

	/** @brief 連続達成ドット 2（Image） */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_StreakDotB = nullptr;

	/** @brief 回転計の下のラベル（TextBlock） */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_GaugeLabel = nullptr;

	/** @brief 示範／練習モードバッジの器（Border）。ブラシ形状はそのままに地色（Tint）だけモードで切替える */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Border_ModeBadge = nullptr;

	/** @brief モードバッジの文字（TextBlock）。文字色はモードで切替える */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_ModeBadge = nullptr;

	/** @brief プロンプトカードの器（任意の Widget）。出現アニメの RenderTransform はここへ掛かる（Render Transform Pivot 0.5,0.5 推奨） */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Panel_PromptCard = nullptr;

	/** @brief プロンプトカードの見出し（TextBlock）。色はトーンで切替える */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_PromptHeadline = nullptr;

	/** @brief プロンプトカードの説明文（TextBlock）。色は触らない */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Text_PromptSubtitle = nullptr;

	/** @brief 散開する装飾円点 1（Image）。基準位置はデザイナー、散開は RenderTranslation だけで動かす */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_SparkDot1 = nullptr;

	/** @brief 散開する装飾円点 2（Image） */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_SparkDot2 = nullptr;

	/** @brief 散開する装飾円点 3（Image） */
	UPROPERTY(BlueprintReadOnly, Category = "Tutorial|Designer", meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_SparkDot3 = nullptr;

	// ==================== 自己構築ウィジェット参照 ====================

	/** @brief ルート全面キャンバス（ネイティブ回帰＝自己構築／Designer 結び付け＝ルートが CanvasPanel のときそれを指す。動的部品の代替先として使う） */
	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas = nullptr;

	/** @brief 外枠付きの全面背景（独立コントロール: 背景） */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> BackgroundBorder = nullptr;

	/** @brief 中央の舞台（角丸のやや明るい領域） */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> StageAreaBorder = nullptr;

	/** @brief 舞台中央の装飾円 */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> StageCircleBorder = nullptr;

	/** @brief 手先の軌道弧（自前描画・独立コントロール） */
	UPROPERTY(Transient)
	TObjectPtr<UTutorialGuideTrackWidget> GuideTrack = nullptr;

	/** @brief 回転計の面部（外側の円） */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> GaugeFaceBorder = nullptr;

	/** @brief 目標線（独立コントロール） */
	UPROPERTY(Transient)
	TObjectPtr<UImage> TargetLineImage = nullptr;

	/** @brief 埋め込んだ腕ガイド（実線＝手／破線＝目標） */
	UPROPERTY(Transient)
	TObjectPtr<UArmGuideWidget> ArmGuide = nullptr;

	/** @brief 埋め込んだ回転計 */
	UPROPERTY(Transient)
	TObjectPtr<URpmGaugeWidget> RpmGauge = nullptr;

	/** @brief 埋め込んだペダル機体（ベクタ自前描画・リール段だけ出す・2026-12-01 追加） */
	UPROPERTY(Transient)
	TObjectPtr<UTutorialPedalTrainerWidget> PedalTrainer = nullptr;

	/** @brief 下の端マーカー */
	UPROPERTY(Transient)
	TObjectPtr<UImage> MarkerLowerImage = nullptr;

	/** @brief 上の端マーカー */
	UPROPERTY(Transient)
	TObjectPtr<UImage> MarkerUpperImage = nullptr;

	/** @brief 連続達成ドット 1 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> StreakDotA = nullptr;

	/** @brief 連続達成ドット 2 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> StreakDotB = nullptr;

	/** @brief 方向矢印バッジ（円） */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> ArrowBadge = nullptr;

	/** @brief 方向矢印（自前描画・独立コントロール）。徽章の幾何中心へ重ねる */
	UPROPERTY(Transient)
	TObjectPtr<UTutorialArrowGlyphWidget> ArrowGlyph = nullptr;

	/** @brief 回転計の下のラベル */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GaugeLabelText = nullptr;

	/** @brief 段タイトル */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText = nullptr;

	/** @brief 右肩の示範／練習モードバッジ（丸角ラベルの器） */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> ModeBadgeBorder = nullptr;

	/** @brief モードバッジの文字 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ModeBadgeText = nullptr;

	/** @brief プロンプトカードの器（出現アニメの変換はここへ掛ける。ネイティブ回帰＝SizeBox／Designer 結び付け＝Panel_PromptCard） */
	UPROPERTY(Transient)
	TObjectPtr<UWidget> PromptCardRoot = nullptr;

	/** @brief プロンプトカードの影 */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> PromptCardShadow = nullptr;

	/** @brief プロンプトカード本体 */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> PromptCard = nullptr;

	/** @brief プロンプトカードの見出し */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PromptHeadlineText = nullptr;

	/** @brief プロンプトカードの説明文 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PromptSubtitleText = nullptr;

	/** @brief 散開する装飾円点 1（独立コントロール） */
	UPROPERTY(Transient)
	TObjectPtr<UImage> SparkDot1 = nullptr;

	/** @brief 散開する装飾円点 2 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> SparkDot2 = nullptr;

	/** @brief 散開する装飾円点 3 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> SparkDot3 = nullptr;

	// ==================== レイアウト（設計寸法 1280x720 基準の px） ====================

	/** @brief 設計寸法 [px]。レイアウト値はこの寸法のときの px で指定し、実際の描画寸法へ等倍率で拡縮する */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D DesignSize = FVector2D(1280.0f, 720.0f);

	/** @brief 外枠からパネル端までの余白 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float PanelMargin = 24.0f;

	/** @brief 背景の角丸半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float PanelCornerRadius = 44.0f;

	/** @brief 舞台領域の余白（左・上・右・下）[px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FMargin StageAreaMargin = FMargin(96.0f, 120.0f, 96.0f, 60.0f);

	/** @brief 舞台領域の角丸半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float StageAreaCornerRadius = 36.0f;

	/** @brief 舞台中央の位置 [px]（腕・回転計・装飾円の中心） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D StageCenter = FVector2D(640.0f, 331.0f);

	/** @brief 舞台中央の装飾円の半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float StageCircleRadius = 222.0f;

	/** @brief 段タイトルの中心位置 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D TitlePosition = FVector2D(640.0f, 70.0f);

	/** @brief 腕の表示高さ [px]（幅は原図の縦横比から自動算出） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "16.0"))
	float ArmDisplayHeight = 250.0f;

	/** @brief 腕の回転軸の位置 [px]（パネル左上基準）。腕はここから右側へ 25〜125 度の範囲で回る */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D ArmPivot = FVector2D(505.0f, 359.0f);

	/** @brief 軌道弧の線幅 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float TrackThickness = 3.0f;

	/** @brief 端マーカー（円）の半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float MarkerDotRadius = 9.0f;

	/** @brief 目標線の片側の長さ [px]（線の中心を腕の先端へ合わせる） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float TargetLineHalfWidth = 170.0f;

	/** @brief 目標線の太さ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float TargetLineThickness = 6.0f;

	/** @brief 方向矢印バッジの、舞台中央からのずれ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D ArrowBadgeOffset = FVector2D(212.0f, 0.0f);

	/** @brief 方向矢印バッジの半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float ArrowBadgeRadius = 30.0f;

	/** @brief 方向矢印（自前描画）の外接矩形の一辺 [px]（徽章の直径の約 0.733。徽章と同じ中心へ置く） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "10.0"))
	float ArrowGlyphBox = 44.0f;

	/** @brief 方向矢印（自前描画）の角の丸み（両辺から切り取る割合。プレビュー確定は 0.17） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0", ClampMax = "0.45"))
	float ArrowCornerRoundness = 0.17f;

	/** @brief ペダル機体（機体のみのベクタ描画）の中心位置 [px]（リール段で機体を舞台左へ置く・2026-12-01 追加） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D MachineCenter = FVector2D(406.0f, 328.0f);

	/** @brief ペダル機体を収める矩形の寸法 [px]（機体の原図比率に合わせて等倍で収める。縦横の余白は中央合わせになる） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "50.0"))
	FVector2D MachineDisplaySize = FVector2D(530.0f, 368.0f);

	/** @brief 回転計を収める正方形の一辺 [px]（中心は舞台中央＋横縦のずれ。針の長さは一辺 × GaugeRadiusRatio） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "50.0"))
	float GaugeBoxSize = 470.0f;

	/** @brief 回転計グループ（面部・回転計・連続達成ドット・ラベル）の、舞台中央からの横のずれ [px]（+X=右。リール段は機体を左へ置くため回転計を右へ寄せる・2026-12-01 追加） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	float GaugeHorizontalOffset = 290.0f;

	/** @brief 回転計グループ（面部・回転計・連続達成ドット・ラベル）の、舞台中央からの縦のずれ [px]（+Y=下。プロンプトカードとの重なりを避けて上へ上げるときは負） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	float GaugeVerticalOffset = -30.0f;

	/** @brief 回転計の面部の半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float GaugeFaceRadius = 196.0f;

	/** @brief 回転計のラベルの、舞台中央からのずれ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D GaugeLabelOffset = FVector2D(0.0f, 154.0f);

	/** @brief 連続達成ドット列の、舞台中央からのずれ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D StreakDotOffset = FVector2D(0.0f, 182.0f);

	/** @brief 連続達成ドット 2 個の中心間隔 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float StreakDotSpacing = 44.0f;

	/** @brief 連続達成ドットの半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float StreakDotRadius = 11.0f;

	/** @brief プロンプトカード（本体）の寸法 [px]。副題が 2 行に折り返しても収まる幅と高さ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D PromptCardSize = FVector2D(1120.0f, 180.0f);

	/** @brief プロンプトカード（本体）の中心位置 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D PromptCardCenter = FVector2D(640.0f, 604.0f);

	/** @brief プロンプトカード内の縦 2 段（見出し:説明文）の高さ配分のうち見出し側の比率（0.8 なら 0.8:1.2。残りが説明文側に回る） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.2", ClampMax = "2.0"))
	float PromptCardHeadlineShare = 0.8f;

	/** @brief プロンプトカードの角丸半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float PromptCardCornerRadius = 30.0f;

	/** @brief プロンプトカードの下へずらして敷く影の量 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float PromptCardShadowOffset = 9.0f;

	/** @brief プロンプトカード内側の余白 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FMargin PromptCardPadding = FMargin(28.0f, 10.0f, 28.0f, 10.0f);

	/** @brief モードバッジの中心位置 [px]（右肩。中央の段タイトルと重ならない位置） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D ModeBadgePosition = FVector2D(1090.0f, 62.0f);

	/** @brief モードバッジの寸法 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout")
	FVector2D ModeBadgeSize = FVector2D(250.0f, 60.0f);

	/** @brief モードバッジの角丸半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float ModeBadgeCornerRadius = 28.0f;

	/** @brief 散開する円点の半径 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Layout", meta = (ClampMin = "0.0"))
	float SparkDotRadius = 5.0f;

	// ==================== 動き ====================

	/** @brief カードの出現時に下から上へ動く量 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.0"))
	float PromptRisePixels = 12.0f;

	/** @brief カードの淡入に掛ける秒数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.01"))
	float PromptFadeSeconds = 0.14f;

	/** @brief カードが拡大の頂点へ達するまでの秒数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.01"))
	float PromptPopSeconds = 0.15f;

	/** @brief 頂点から等倍へ戻るまでの秒数（Pop と合わせて出現アニメの全長になる） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.01"))
	float PromptSettleSeconds = 0.13f;

	/** @brief 出現直後のカードの倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.1"))
	float PromptStartScale = 0.87f;

	/** @brief 一度だけ跳ね上がる倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.1"))
	float PromptPeakScale = 1.045f;

	/** @brief 円点が散開して消えるまでの秒数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.01"))
	float DotBurstSeconds = 0.24f;

	/** @brief 円点が散開する距離 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.0"))
	float DotBurstDistance = 60.0f;

	/** @brief 方向矢印バッジ（円と矢印）を案内の動く向きへ軽く押す量 [px]（設計寸法基準。2026-12-01 追加） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.0"))
	float GuideNudgePixels = 24.0f;

	/** @brief 軽押しが出てから元へ戻るまでの秒数（前半で押し出し、後半で戻る。2026-12-01 追加） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Motion", meta = (ClampMin = "0.01"))
	float GuideNudgeSeconds = 0.32f;

	// ==================== 配色（線形色） ====================

	/** @brief 外枠の背景色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PanelBackgroundColor = FLinearColor(0.0075f, 0.0369f, 0.0423f, 1.0f);

	/** @brief 外枠の輪郭色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PanelOutlineColor = FLinearColor(0.0423f, 0.1222f, 0.1248f, 1.0f);

	/** @brief 舞台領域の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor StageAreaColor = FLinearColor(0.0091f, 0.0467f, 0.0513f, 1.0f);

	/** @brief 舞台中央の装飾円の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor StageCircleColor = FLinearColor(0.0123f, 0.0666f, 0.0666f, 1.0f);

	/** @brief 段タイトルの色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor TitleColor = FLinearColor(0.75f, 0.67f, 0.52f, 1.0f);

	/** @brief 軌道弧の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor TrackColor = FLinearColor(0.0823f, 0.2270f, 0.1946f, 1.0f);

	/** @brief 端マーカーの塗り色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor MarkerColor = FLinearColor(0.0123f, 0.0666f, 0.0666f, 1.0f);

	/** @brief 端マーカーの輪郭色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor MarkerOutlineColor = FLinearColor(0.2384f, 0.4509f, 0.3564f, 1.0f);

	/** @brief 目標線の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor TargetLineColor = FLinearColor(0.6654f, 0.7992f, 0.7157f, 1.0f);

	/** @brief 方向矢印バッジの塗り色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor ArrowBadgeColor = FLinearColor(0.0152f, 0.0762f, 0.0723f, 1.0f);

	/** @brief 方向矢印バッジの輪郭色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor ArrowBadgeOutlineColor = FLinearColor(0.1222f, 0.3467f, 0.2662f, 1.0f);

	/** @brief 方向矢印（↑／↓）の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor ArrowColor = FLinearColor(0.3230f, 0.8069f, 0.4125f, 1.0f);

	/** @brief 回転計の面部（外側）の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor GaugeFaceColor = FLinearColor(0.0052f, 0.0273f, 0.0308f, 1.0f);

	/** @brief 回転計の面部の輪郭色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor GaugeFaceOutlineColor = FLinearColor(0.1145f, 0.3140f, 0.2831f, 1.0f);

	/** @brief 回転計のラベルの色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor GaugeLabelColor = FLinearColor(0.4852f, 0.6372f, 0.5841f, 1.0f);

	/** @brief 連続達成ドットの点灯色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor StreakDotColor = FLinearColor(0.3230f, 0.8069f, 0.4125f, 1.0f);

	/** @brief 連続達成ドットの未点灯色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor StreakDotOffColor = FLinearColor(0.0823f, 0.2270f, 0.1946f, 1.0f);

	/** @brief プロンプトカードの地色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptCardColor = FLinearColor(0.66f, 0.55f, 0.38f, 1.0f);

	/** @brief プロンプトカードの輪郭色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptCardOutlineColor = FLinearColor(0.71f, 0.63f, 0.48f, 1.0f);

	/** @brief プロンプトカードの影の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptCardShadowColor = FLinearColor(0.0040f, 0.0212f, 0.0242f, 1.0f);

	/** @brief プロンプトカードの説明文の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptSubtitleColor = FLinearColor(0.0545f, 0.1196f, 0.1022f, 1.0f);

	/** @brief 見出しの色（通常の説明） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptToneNeutralColor = FLinearColor(0.0075f, 0.0409f, 0.0356f, 1.0f);

	/** @brief 見出しの色（練習開始） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptTonePracticeColor = FLinearColor(0.0137f, 0.1022f, 0.1329f, 1.0f);

	/** @brief 見出しの色（達成） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptToneGoodColor = FLinearColor(0.0185f, 0.1248f, 0.0578f, 1.0f);

	/** @brief 見出しの色（促し） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptToneNudgeColor = FLinearColor(0.1946f, 0.0782f, 0.0f, 1.0f);

	/** @brief 見出しの色（注意） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptToneWarnColor = FLinearColor(0.2746f, 0.0137f, 0.0137f, 1.0f);

	/** @brief 見出しの色（装置確認） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PromptToneDeviceColor = FLinearColor(0.1946f, 0.0467f, 0.0f, 1.0f);

	/** @brief 散開する円点の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor SparkDotColor = FLinearColor(0.3230f, 0.8069f, 0.4125f, 1.0f);

	/** @brief モードバッジの地色（見本。柔らかい暖色） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor DemoModeBadgeBackgroundColor = FLinearColor(0.78f, 0.63f, 0.44f, 1.0f);

	/** @brief モードバッジの文字色（見本。暖色地の上の濃い色） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor DemoModeBadgeTextColor = FLinearColor(0.12f, 0.08f, 0.03f, 1.0f);

	/** @brief モードバッジの地色（練習。柔らかい薄緑） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PracticeModeBadgeBackgroundColor = FLinearColor(0.63f, 0.80f, 0.62f, 1.0f);

	/** @brief モードバッジの文字色（練習。薄緑地の上の濃い色） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Color")
	FLinearColor PracticeModeBadgeTextColor = FLinearColor(0.016f, 0.11f, 0.05f, 1.0f);

	// ==================== 回転計の拡大表示スタイル ====================

	/** @brief 埋め込んだ回転計へ下のスタイル値を反映するか（false なら回転計クラスの既定値のまま） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	bool bApplyGaugeStyle = true;

	/** @brief 針の長さ＝収めた正方形の短辺 × この値（0.32 なら 33 等分の目盛りも含めて面部の円の内側に収まり、段タイトルやカードとぶつからない） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float GaugeRadiusRatio = 0.32f;

	/** @brief 針の軸の位置（ローカルサイズ比） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	FVector2D GaugeCenterRatio = FVector2D(0.5f, 0.62f);

	/** @brief 数字ラベルのフォントサイズ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge", meta = (ClampMin = "6", ClampMax = "64"))
	int32 GaugeScaleLabelFontSize = 26;

	/** @brief 主目盛りの線幅 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge", meta = (ClampMin = "1.0"))
	float GaugeMajorTickThickness = 5.0f;

	/** @brief 針の線幅 [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge", meta = (ClampMin = "1.0"))
	float GaugeNeedleThickness = 9.0f;

	/** @brief 判定区間の帯の太さ（半径比） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float GaugeZoneBandRatio = 0.09f;

	/** @brief 遅すぎ区間の帯の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	FLinearColor GaugeTooSlowZoneColor = FLinearColor(0.9301f, 0.5647f, 0.1714f, 1.0f);

	/** @brief 適正区間の帯の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	FLinearColor GaugeSafeZoneColor = FLinearColor(0.3230f, 0.8069f, 0.4125f, 1.0f);

	/** @brief 速すぎ区間の帯の色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	FLinearColor GaugeDangerZoneColor = FLinearColor(0.9132f, 0.3230f, 0.2270f, 1.0f);

	/** @brief 目盛りの色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	FLinearColor GaugeTickColor = FLinearColor(0.6654f, 0.7992f, 0.7157f, 1.0f);

	/** @brief 数字ラベルの色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	FLinearColor GaugeScaleLabelColor = FLinearColor(0.6654f, 0.7992f, 0.7157f, 1.0f);

	/** @brief 針の色（未判定） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	FLinearColor GaugeNeedleColor = FLinearColor(1.0f, 0.8714f, 0.6240f, 1.0f);

	/** @brief 針の色（適正） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	FLinearColor GaugeNeedleGoodColor = FLinearColor(0.3230f, 0.8069f, 0.4125f, 1.0f);

	/** @brief 針の色（遅すぎ） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	FLinearColor GaugeNeedleTooSlowColor = FLinearColor(0.9301f, 0.5647f, 0.1714f, 1.0f);

	/** @brief 針の色（速すぎ） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Gauge")
	FLinearColor GaugeNeedleTooFastColor = FLinearColor(0.9132f, 0.3230f, 0.2270f, 1.0f);

	// ==================== 文字 ====================

	/** @brief 段タイトルのフォントサイズ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Text", meta = (ClampMin = "10"))
	float TitleFontSize = 38.0f;

	/** @brief 見出しのフォントサイズ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Text", meta = (ClampMin = "10"))
	float PromptHeadlineFontSize = 36.0f;

	/** @brief 説明文のフォントサイズ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Text", meta = (ClampMin = "10"))
	float PromptSubtitleFontSize = 28.0f;

	/** @brief 回転計のラベルのフォントサイズ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Text", meta = (ClampMin = "10"))
	float GaugeLabelFontSize = 26.0f;

	/** @brief モードバッジのフォントサイズ [px] */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Text", meta = (ClampMin = "10"))
	float ModeBadgeFontSize = 28.0f;

	// ==================== 埋め込む Widget のクラス ====================

	/** @brief 回転計のクラス。既定は /Game/UI/WBP_RpmGauge。子 Blueprint で既定値を調整したものへ差し替えられる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Widgets")
	TSubclassOf<URpmGaugeWidget> RpmGaugeClass = nullptr;

	/** @brief ペダル機体のクラス。既定はネイティブクラス（子 Blueprint で配色や寸法を調整したものへ差し替えられる・2026-12-01 追加） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Widgets")
	TSubclassOf<UTutorialPedalTrainerWidget> PedalTrainerClass = nullptr;

	/** @brief 腕ガイドのクラス。既定はネイティブクラス（子 Blueprint で原図や角度を調整したものへ差し替えられる） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Widgets")
	TSubclassOf<UArmGuideWidget> ArmGuideClass = nullptr;

	// ==================== デザイナー預覧 ====================

	/**
	 * @brief デザイナーで出す表示サンプル（エディタの預覧インスタンスだけで適用。ゲーム中は読まない）
	 * @note Class Defaults で切り替えると WBP デザイナーとレベルビューポートの預覧が段の見本・練習・通過の姿になる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tutorial|Preview")
	ETutorialPanelPreview PreviewMode = ETutorialPanelPreview::None;

	// ==================== 内部状態（表示だけを覚える） ====================

	/** @brief 適用中の等倍率（描画寸法 ÷ 設計寸法） */
	float AppliedScale = 1.0f;

	/** @brief 前回レイアウトを適用した描画寸法 [px] */
	FVector2D AppliedLocalSize = FVector2D::ZeroVector;

	/** @brief 現在表示中のカードの識別子（出現アニメの再生判定） */
	FString PromptCardKey;

	/** @brief カードが表示中か */
	bool bPromptCardVisible = false;

	/** @brief 現在のカードが出てから経過した秒数 */
	float PromptAge = 0.0f;

	/** @brief 円点の散開開始から経過した秒数（負なら散開していない） */
	float DotBurstAge = -1.0f;

	/** @brief 方向矢印バッジの軽押しの開始から経過した秒数（負なら動いていない。2026-12-01 追加） */
	float GuideNudgeAge = -1.0f;

	/** @brief 軽押しの向き（true=上へ。矢印が上へ動いている間） */
	bool bGuideNudgeUpward = true;

	/** @brief 円と矢印へ前回掛けた軽押しの量 [px]（同じ値の再設定を避ける） */
	float GuideNudgeOffsetPixels = 0.0f;

	/** @brief 目標線を表示中か */
	bool bTargetLineVisible = false;

	/** @brief 目標線の高さ（0.0〜1.0） */
	float TargetLinePercent = 0.0f;

	/** @brief 端マーカーを表示中か */
	bool bEndMarkersVisible = false;

	/** @brief 方向矢印を表示中か */
	bool bDirectionArrowVisible = false;

	/** @brief 方向矢印が上向きか */
	bool bDirectionArrowUp = true;

	/** @brief 回転計へ最後に指定した遅すぎ閾値 */
	float AppliedGaugeMinRPM = 0.0f;

	/** @brief 回転計へ最後に指定した速すぎ閾値 */
	float AppliedGaugeMaxRPM = 0.0f;

	/** @brief フォントを適用したときの等倍率（変わったときだけフォントを作り直す） */
	float FontAppliedScale = 0.0f;

	/** @brief 腕のステージを表示中か（部品ごとの表示要求とは別に持つ） */
	bool bArmStageShown = false;

	/** @brief 回転計のステージを表示中か */
	bool bGaugeStageShown = false;

	/** @brief 現在のカードのトーン（フォントを作り直したときに色を復元するため） */
	ETutorialPromptTone PromptTone = ETutorialPromptTone::Neutral;

	/** @brief カードの変換を変更したか（アニメ終了後に等倍へ戻すための印） */
	bool bPromptTransformDirty = false;

	/** @brief 最後に点灯した連続達成ドットの数（同じ値の再設定を避ける） */
	int32 LastStreakLit = -1;

	/** @brief モードバッジを表示中か（レイアウトのやり直しでも現在状態を復元するため覚える） */
	bool bModeBadgeVisible = false;

	/** @brief モードバッジの現在モード（true=見本／false=練習） */
	bool bModeBadgeDemo = true;

	// ==================== Designer 結び付けの内部状態 ====================

	/** @brief 子 WBP の Designer 木に結び付いているか（false＝ネイティブ自己構築） */
	bool bDesignerLayout = false;

	/** @brief Designer の動的部品を生成し、通常コントロールの可視状態を覚えたか */
	bool bDesignerComponentsCreated = false;

	/** @brief Designer の通常コントロールの、結び付け時点の可視状態（表示時に元へ戻すため。キーは弱参照） */
	TMap<TWeakObjectPtr<UWidget>, ESlateVisibility> DesignerOriginalVisibility;

	/** @brief 前回レイアウトに使った腕スペースの実寸 [px]（変わったときだけ配置し直す） */
	FVector2D LastDesignerArmSpaceSize = FVector2D::ZeroVector;

	/** @brief 前回レイアウトに使った回転計スペースの実寸 [px] */
	FVector2D LastDesignerGaugeSpaceSize = FVector2D::ZeroVector;

	/** @brief 動的部品の行き先が無くて警告ログを出したか（腕／回転計で 1 回ずつ） */
	bool bDesignerArmSpaceWarningLogged = false;

	/** @brief 最後に適用した表示サンプル（デザイナーで PreviewMode が変わったときだけやり直す） */
	ETutorialPanelPreview LastAppliedPreview = ETutorialPanelPreview::None;

#if WITH_EDITOR
	/** @brief デザイナー用 Ticker のハンドル（AddTicker の戻り値＝弱参照ハンドル。二重登録防止・解除用） */
	FTSTicker::FDelegateHandle DesignTickerHandle;
#endif
};
