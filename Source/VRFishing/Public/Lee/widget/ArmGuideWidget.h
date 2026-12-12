// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
// 2026.12.02 Lee startーーー デザイナー用プレビュー腕 slot のアンカー保持 ーーー
#include "Widgets/Layout/Anchors.h"
// 2026.12.02 Lee endーーー
#include "Lee/component/FishingStateHandUpDown.h"
#include "ArmGuideWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UImage;
class UMaterialInterface;
class UTextBlock;
class UTexture2D;
class UVerticalBox;

// 2026.12.01 Lee startーーー 親 Widget へ埋め込むためのレイアウト指定 ーーー
/**
 * @brief 他の Widget（チュートリアルパネルなど）へ腕ガイドを埋め込むときのレイアウト指定。
 * @note すべて設計 px。呼び出し側が画面倍率を掛けた値を渡すこと（本 Widget は倍率を知らない）。
 */
struct FArmGuideEmbeddedLayout
{
	/** @brief 腕の表示高さ [px]。幅は原図の縦横比から自動算出する */
	float ArmDisplayHeight = 162.0f;

	/** @brief 回転軸（pivot）を置く位置。埋め込み先 Widget のローカル座標（左上基準） */
	FVector2D ArmPivotPosition = FVector2D(0.0f, 0.0f);
};
// 2026.12.01 Lee endーーー

/**
 * @brief 原図手臂 UI の表示モード（釣りフェーズとの対応は FishFightMeterWidget 側で解決する）。
 */
UENUM(BlueprintType)
enum class EArmGuideMode : uint8
{
	Hidden     UMETA(DisplayName = "非表示"),
	Ready      UMETA(DisplayName = "準備"),
	HandUpDown UMETA(DisplayName = "上下運動"),
	Catching   UMETA(DisplayName = "つりあげ"),
	/** 手部可動範囲測定（単人テスト用）。文案・矢印の有無は追加入力で指定する */
	Measurement UMETA(DisplayName = "測定")
};

/**
 * @brief 原図手臂 UI への最小入力セット（独立デモ/テスト用に全項目 BlueprintReadWrite）。
 * @note ゲームデータ→表示の変換のみを行い、判定ロジックは含まない。
 *       Mode が Measurement のときだけ末尾 3 項目（…Text / bShowArrow）を使い、他モードは参照しない。
 */
USTRUCT(BlueprintType)
struct FArmGuideInput
{
	GENERATED_BODY()

	/** @brief 表示モード（Reel／Result は Hidden でパネルごと非表示） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	EArmGuideMode Mode = EArmGuideMode::Hidden;

	/** @brief センサの手位置が有効か（HandHeightDetectorComponent::GetEffectiveHandZCm の戻り値） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	bool bHandValid = false;

	/** @brief 現在の手の高さ（0.0〜1.0）。bHandValid=false のときは使用しない（0 を達成扱いにしない） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	float HandPercent = 0.0f;

	/** @brief 目標（破線）位置が有効か（Ready 閾値の反射読み取り失敗時は false） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	bool bTargetValid = false;

	/** @brief 目標の高さ（0.0〜1.0）。bTargetValid=false のときは破線ごと非表示にする */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	float TargetPercent = 0.0f;

	/** @brief 上下運動ステートの矢印状態（文案と矢印方向の決定に使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	EFishArrowState ArrowState = EFishArrowState::MovingUp;

	/** @brief 残り時間表示を出すか（上下運動フェーズのみ true） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	bool bShowTimer = false;

	/** @brief 残り運動時間（秒）。「のこり N びょう」として表示する */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	float RemainingSeconds = 0.0f;

	// ==================== 測定モード（Measurement）だけで使う追加入力 ====================

	/** @brief 行動提示テキスト（2 行目以降。空なら非表示）。測定の状態ごとに呼び出し側が組み立てる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	FText MeasurementPromptText;

	/**
	 * @brief 状態テキスト（最終行）。残り時間を表示しないときに出す。空なら非表示。
	 * @note この領域は折り返さないため、1 行に収まる短い文案に限る
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	FText MeasurementStatusText;

	/** @brief 方向矢印を出すか（向きは ArrowState から決める。上昇／下降以外の状態では出さない） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide")
	bool bShowArrow = false;
};

/**
 * @brief 原図手臂（ユーザー提供 PNG を未加工のまま使う）を回転表示するガイド子 Widget（表示専用）。
 * @note デザイナーで作成された WidgetTree を使用し、ルートが無ければ C++ で構築する。
 *       FishFightMeterWidget はデザイナーで配置した子を優先し、無ければ実行時に生成する。
 *       単独でも CreateWidget + ApplyGuideInput() でデモ表示できる。
 *       回転は「原図 alpha 下端円弧の最小二乗フィット中心」を pivot とし、
 *       実線（現在手）／破線（目標）の同軸 2 枚で構成する。補間・自前アニメは行わない。
 */
UCLASS(BlueprintType, Blueprintable)
class VRFISHING_API UArmGuideWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UArmGuideWidget(const FObjectInitializer& ObjectInitializer);

protected:
	/** @brief 初期化。WidgetTree にパネル・同軸 2 枚の腕 Image・提示テキスト群を構築する（ネイティブ初期化フック） */
	virtual void NativeOnInitialized() override;

	/** @brief デザイナーだけで腕の配置を同期し、編集可能な入力例を表示する。 */
	virtual void NativePreConstruct() override;

	/** @brief デザイナーに埋め込まれた場合も、Slate のプロパティ同期時に入力例を表示する。 */
	virtual void SynchronizeProperties() override;

	/** @brief 生成時に腕のブラシと配置を同期し、最後の実入力を反映する。 */
	virtual void NativeConstruct() override;

	/**
	 * @brief Slate ウィジェットの再構築。エディタの預覧では有効な PlayerContext が無く NativeOnInitialized／
	 *        NativeConstruct が呼ばれないため、根が無ければ Super が根を読む前にここで木を組み立てる
	 * @note 構築後は NativeConstruct と同じブラシ適用（ApplyArmBrushes）と最後の入力の反映（LastInput）を行う。
	 *       冪等：ゲーム中は Initialize→NativeOnInitialized で構築済みのため何もせず、既存の経路（本編 HUD の
	 *       ApplyDesignerTemplate によるレイアウト複写を含む）は不変
	 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

public:
	// ==================== 入力 I/F（独立デモ可能） ====================

	/**
	 * @brief ガイド表示を一括更新する（毎フレーム呼び出し前提・変化検出付きで点滅しない）。
	 * @param InInput 表示入力（モード・手位置・目標位置・矢印状態・残り時間）
	 * @note 純表示処理。ゲーム判定には触れない。デモ／テストは BP から直接呼び出せる。
	 */
	UFUNCTION(BlueprintCallable, Category = "ArmGuide")
	void ApplyGuideInput(const FArmGuideInput& InInput);

	/** @brief 最後に適用した入力のコピー（デバッグ確認用） */
	UFUNCTION(BlueprintPure, Category = "ArmGuide")
	FArmGuideInput GetLastInput() const { return LastInput; }

	/** @brief デザイナーで配置した腕ガイドが実行時に利用できる構成かを返す。 */
	bool HasDesignerLayout() const;

	/**
	 * @brief WBP デザイナー用テンプレート（ArmGuidePreview／ArmGuidePreviewText／ArmGuidePreviewSolid）のレイアウトを実
	 *        ウィジェットへ複写する（WBP の現在設定が優先。テンプレート無し時は既定レイアウトを保持）。
	 * @param PreviewPanel プレビュー用 Border。slot レイアウト（アンカー・位置寸法・アライメント）と
	 *                     padding を実パネルへ写す。無指定ならパネルは触らない
	 * @param PreviewText  プレビュー用 TextBlock。slot レイアウトを文字エリア（PromptBox）へ写す。
	 *                     無指定なら文字エリアは触らない。プレビューの文言自体は複写しない
	 * @param PreviewArm   プレビュー用の腕 Image（ArmGuidePreviewSolid 相当。実線が無ければ破線でもよい）。
	 *                     2026.12.02 追加。その Canvas slot（アンカー・位置・寸法・アライメント）を実腕 2 枚へ写し、
	 *                     アライメントを回転軸 UV としても使う（定位点＝回転軸）。無指定・複写元の階層が
	 *                     PreviewPanel の内容キャンバス直下でない・値が無効のときは腕 2 枚を触らない（既定レイアウト）。
	 *                     プレビューの描画角・brush・ZOrder は複写しない（描画角は実データで毎フレーム決まる）
	 * @note CreateWidget 直後に 1 回呼ぶ想定。毎フレームの再計算・上書きは行わない。
	 *       BP からの呼び出しを想定しないため UFUNCTION にはしない。
	 */
	void ApplyDesignerTemplate(const UBorder* PreviewPanel, const UTextBlock* PreviewText, const UImage* PreviewArm = nullptr);

	// 2026.12.01 Lee startーーー 親 Widget への埋め込み（チュートリアルパネル用） ーーー
	/**
	 * @brief 親 Widget の全面へ埋め込むレイアウトを適用する（純表示。本編 HUD からは呼ばない）。
	 * @param InLayout 腕の表示高さと回転軸位置（親 Widget のローカル座標）
	 * @note パネル背景を描かなくし、文案エリア（矢印・文案・残り時間）を畳んで腕 2 枚だけにする。
	 *       WidgetTree 未構築のときは値を覚えるだけでは構築後に BuildWidgetTree が反映する
	 *       （CreateWidget 直後でも追加順でも同じ結果になる）。腕の角度写像・pivot UV は本編と同一
	 */
	void ApplyEmbeddedLayout(const FArmGuideEmbeddedLayout& InLayout);

	/**
	 * @brief 手先（原図の上端中心）のローカル座標を手高割合から求める（読み取りのみ）。
	 * @param Percent 手高割合（0.0=最下端 〜 1.0=最上端）
	 * @param OutPosition 手先のローカル座標。失敗時は変化しない
	 * @return 計算できたら true（腕が未構築・表示高さが 0 以下のときは false）
	 * @note 親 Widget が目標マーカーや目標線を腕の先端へ揃えるときに使う。角度は ComputeArmAngleDeg と同一写像
	 */
	bool ComputeArmTipLocalPosition(float Percent, FVector2D& OutPosition) const;

	/**
	 * @brief 手先が掃引する弧のパラメータを返す（読み取りのみ）。
	 * @param OutPivot 回転軸のローカル座標
	 * @param OutRadius 回転軸から手先までの距離 [px]
	 * @param OutStartAngleDeg 手高 0% の描画角（度・0=真上・時計回り正）
	 * @param OutEndAngleDeg 手高 100% の描画角
	 * @return 取得できたら true（腕が未構築・表示高さが 0 以下のときは false）
	 */
	bool GetArmSweep(FVector2D& OutPivot, float& OutRadius, float& OutStartAngleDeg, float& OutEndAngleDeg) const;
	// 2026.12.01 Lee endーーー

protected:
	// ==================== 表示設定 ====================

#if WITH_EDITORONLY_DATA
	/** @brief デザイナーで描画する入力例。実行時の入力や状態には反映しない。 */
	UPROPERTY(EditAnywhere, Category = "ArmGuide|Preview")
	FArmGuideInput DesignerPreviewInput;
#endif

	/**
	 * @brief パネル寸法の既定値（デザインキャンバス px）。
	 * @note WBP に ArmGuidePreview テンプレートがあれば、その slot レイアウトと padding を実行時
	 *       に複写してこちらを上書きする（WBP レイアウト優先・以後は WBP で調整する）。
	 *       テンプレートが無い旧資産のときだけこの既定値を使う。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout")
	FVector2D PanelSize = FVector2D(540.0f, 220.0f);

	/** @brief 画面下端からパネル下端までの余白（デザインキャンバス px） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout")
	float PanelBottomMargin = 40.0f;

	/** @brief パネル背景色（浅色半透明・角丸） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout")
	FLinearColor PanelColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.62f);

	/** @brief パネル背景の角丸半径（デザインキャンバス px） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout", meta = (ClampMin = "0.0"))
	float PanelCornerRadius = 24.0f;

	/**
	 * @brief 文字色（白）。
	 * @note 背景なし表示のため白色へ変更。SetupTextStyle が Roboto 太字＋文字色と同色の
	 *       1px アウトライン（白の同色拡縁・黒縁ではない）で仮名まで太く描画する
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout")
	FLinearColor PanelTextColor = FLinearColor::White;

	/** @brief 提示文案のフォントサイズ（2026-10-28 に約 20% 拡大：34→41） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout", meta = (ClampMin = "8.0"))
	float PromptFontSize = 41.0f;

	/** @brief 方向矢印のフォントサイズ（同約 20% 拡大：44→53） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout", meta = (ClampMin = "8.0"))
	float ArrowFontSize = 53.0f;

	/** @brief 残り時間のフォントサイズ（同約 20% 拡大：24→29） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout", meta = (ClampMin = "8.0"))
	float TimerFontSize = 29.0f;

	/**
	 * @brief 腕の表示高さ（デザインキャンバス px。幅は原図の縦横比 958/1642 から自動算出し引き伸ばさない）。
	 * @note 2026-10-28 に約 20% 拡大（135→162）。回転軸 UV・配置座標・角度写像は不変で、
	 *       実線／破線の 2 枚がこの高さを共用する。拡大後の全回転範囲での見え方（はみ出し等）は
	 *       旧 135 の包囲計算をそのまま適用できないため、PIE での目視確認待ち。
	 *       2026.12.02：WBP のプレビュー腕 slot が複写されたときは縦横とも DesignerArmSize を優先し、
	 *       この値は複写した slot の高さに合わせて更新される（GetArmSweep の半径計算との整合を保つため）。
	 *       テンプレートが無い旧資産のときだけこの既定値がそのまま使われる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout", meta = (ClampMin = "16.0"))
	float ArmDisplayHeight = 162.0f;

	/** @brief パネル幅のうち左側の腕エリアが占める割合（0.1〜0.9） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Layout", meta = (ClampMin = "0.1", ClampMax = "0.9"))
	float ArmZoneWidthRatio = 0.45f;

	// ==================== 回転設定 ====================

	/** @brief 手角度（度）：手高 0%（最下）のとき。原図直立＝0 度、UMG の描画角（時計回り正）でそのまま使う */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Rotation")
	float ArmAngleAtZeroPercent = 125.0f;

	/** @brief 手角度（度）：手高 100%（最上）のとき。既定 25 度＝「125 - 100 * p」の上端側 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Rotation")
	float ArmAngleAtOnePercent = 25.0f;

	/**
	 * @brief 回転軸の UV（原図 alpha 下端円弧の最小二乗フィット中心）。
	 * @note v3 の pivot は使わず原図から再フィットした値（Saved/Codex/arm-source-acceptance.json）。
	 *       2026.12.02：WBP のプレビュー腕 slot が複写されたときはその slot アライメントで上書きされる
	 *       （slot の定位点と描画変換の回転中心を同じ値にして「定位点＝回転軸」を保つ）。
	 *       テンプレートが無い旧資産のときだけこの既定値がそのまま使われる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Rotation")
	FVector2D ArmPivotUV = FVector2D(0.5328015f, 0.9102468f);

	/**
	 * @brief pivot を置くパネル内容領域座標（左上基準・padding 後の GuideCanvas 内 px）。
	 * @note 既定 (32,112) は「表示高 135 で 25〜125 度全角度の alpha 包囲範囲が
	 *       内容 504x192／左側アクション領域に収まる」実測計算に基づく（Codex レビュー 2026-10-21）。
	 *       2026.12.02：WBP のプレビュー腕 slot が複写されたときはその slot 位置で上書きされる。
	 *       テンプレートが無い旧資産のときだけこの既定値がそのまま使われる
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Rotation")
	FVector2D ArmPivotPosition = FVector2D(32.0f, 112.0f);

	// ==================== アセット参照（ハード参照でパッケージ収集を保証） ====================

	/** @brief 原図テクスチャ（実線アーム。/Game/UI/ArmGuide/T_ArmOriginal。未導入時は実線のみ縮退） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Assets")
	TObjectPtr<UTexture2D> ArmTexture = nullptr;

	/** @brief 破線アーム用 UI マテリアル（同源 alpha 輪郭。/Game/UI/ArmGuide/M_ArmGuideDashed。未導入時は破線のみ縮退） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ArmGuide|Assets")
	TObjectPtr<UMaterialInterface> DashedArmMaterial = nullptr;

	// ==================== 固定文案（子ども向けひらがな・変更容易化のためメンバ化） ====================

	/** @brief センサ無効時の待機文案（手位置データが来るまでの暫定表示） */
	FText WaitingForHandText = FText::FromString(TEXT("じゅんび ちゅう"));

	/** @brief Ready：閾値より手が高いとき */
	FText ReadyLowerText = FText::FromString(TEXT("てを おろしてね"));

	/** @brief Ready：閾値達成（保持タイマーは表示しない） */
	FText ReadyHoldText = FText::FromString(TEXT("そのまま まってね"));

	/** @brief 上下運動：上昇中 */
	FText UpDownRiseText = FText::FromString(TEXT("あげてね"));

	/** @brief 上下運動：下降中 */
	FText UpDownLowerText = FText::FromString(TEXT("おろしてね"));

	/** @brief 上下運動：上端で待機（もう少し上げる） */
	FText UpDownMoreTopText = FText::FromString(TEXT("もうすこし うえへ"));

	/** @brief 上下運動：下端で待機（もう少し下げる） */
	FText UpDownMoreBottomText = FText::FromString(TEXT("もうすこし したへ"));

	/** @brief つりあげ：手を頭上へ */
	FText CatchingLiftText = FText::FromString(TEXT("てを あたまより うえへ"));

	/** @brief 上向き矢印（フォントで表示できる記号のみ使用。v3 素材は使わない） */
	FText ArrowUpGlyph = FText::FromString(TEXT("↑"));

	/** @brief 下向き矢印 */
	FText ArrowDownGlyph = FText::FromString(TEXT("↓"));

private:
	// ==================== 内部処理 ====================

	/** @brief WidgetTree の構築（OnInitialized から 1 回だけ呼ぶ。RootWidget 未設定時のみ。エディタ預覧では RebuildWidget からも呼ぶ） */
	void BuildWidgetTree();

	/** @brief 実線を基準に破線の Canvas スロットと回転軸を揃える。描画順は各画像の設定を保つ。 */
	void SynchronizeDesignerArmLayout();

	/** @brief 実入力とデザイナー入力例の共通表示処理。入力の履歴は更新しない。 */
	void UpdateGuideDisplay(const FArmGuideInput& InInput);

#if WITH_EDITORONLY_DATA
	/** @brief デザイナーの初期表示とプロパティ編集に、同じ入力例を反映する。 */
	void ApplyDesignerPreview();
#endif

	/**
	 * @brief 腕 2 枚のブラシを適用する（実線＝原図テクスチャ／破線＝同源 alpha の UI マテリアル）。
	 * @note NativeConstruct と RebuildWidget（エディタ預覧）の共通部。アセット未導入時は警告を出して腕を非表示のままにする
	 */
	void ApplyArmBrushes();

	/** @brief 腕 Image の Canvas スロット設定（同寸・同位置・同 pivot で 2 枚を重ねる） */
	void ApplyArmImageSlot(UImage* ArmImage, int32 ZOrder);

	/** @brief テキストへフォントサイズ・色・中央揃えを適用する */
	void SetupTextStyle(UTextBlock* Text, float FontSize) const;

	/** @brief 手高（0.0〜1.0）から腕の回転角（度）を算出する（「125 - 100 * p」写像） */
	float ComputeArmAngleDeg(float Percent) const;

	/** @brief パネル全体の表示切替（変化時のみ SetVisibility する） */
	void SetPanelVisible(bool bVisible);

	/**
	 * @brief テキストを変化検出付きで適用する（同じ文字列・可視性の再設定を避けて点滅を防ぐ）
	 * @param Text 対象テキスト
	 * @param NewText 新しい文字列
	 * @param bVisible 可視化するか（false で Collapsed）
	 */
	void ApplyTextIfChanged(UTextBlock* Text, const FText& NewText, bool bVisible);

	// 2026.12.02 Lee startーーー デザイナー用プレビュー腕の slot 複写 ーーー
	/**
	 * @brief プレビュー腕 Image の Canvas slot（アンカー・位置・寸法・アライメント）を読み取り、
	 *        実腕 2 枚の slot へ反映する（ApplyDesignerTemplate から呼ぶ）。
	 * @param PreviewArm   プレビュー腕 Image（実線または破線）
	 * @param PreviewPanel プレビュー用 Border（座標系の対応確認に使う）
	 * @return 複写できたら true。複写元が無い・階層が一致しない・値が無効のときは false（腕は既定のまま）
	 * @note 実行時の GuideCanvas は PanelBorder の内容キャンバスなので、複写元も PreviewPanel の
	 *       内容キャンバス直下でなければ座標系がずれる。その場合は複写しない（デザイナーと PIE を同じ
	 *       レイアウト源にする趣旨上、中途半端な複写より既定値への退避を優先する）。
	 *       プレビューの描画角（デザイナー示意用の 90／55 度等）は読まず、実腕の角度は毎フレームの
	 *       実データで決まる（ApplyGuideInput）。brush・ZOrder も複写しない
	 */
	bool ApplyDesignerArmLayout(const UImage* PreviewArm, const UBorder* PreviewPanel);

	/** @brief デザイナーのプレビュー腕 slot から読み取った表示寸法 [px]。(0,0)＝未適用（ArmDisplayHeight と原図縦横比から自動算出） */
	FVector2D DesignerArmSize = FVector2D::ZeroVector;

	/** @brief デザイナーのプレビュー腕 slot から読み取ったアンカー。未適用時は点アンカー (0,0) */
	FAnchors DesignerArmAnchors = FAnchors(0.0f, 0.0f, 0.0f, 0.0f);
	// 2026.12.02 Lee endーーー

	// 2026.12.01 Lee startーーー 埋め込みレイアウトの内部処理 ーーー
	/** @brief 覚えている埋め込みレイアウトを構築済み WidgetTree へ反映する（パネル全面化・文案畳み・腕 2 枚の再配置） */
	void ApplyEmbeddedLayoutToTree();

	/** @brief 埋め込みレイアウト適用済みか（BuildWidgetTree の末尾で判定する） */
	bool bEmbedded = false;

	/** @brief 埋め込みレイアウト（ApplyEmbeddedLayout で受けた値） */
	FArmGuideEmbeddedLayout EmbeddedLayout;
	// 2026.12.01 Lee endーーー

	/** @brief ルートと子要素を C++ で生成したかを示す。 */
	bool bUsesNativeWidgetTree = false;

	/** @brief ルート全面キャンバス（FishFightMeterWidget のルートと同寸法になる） */
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> RootCanvas = nullptr;

	/** @brief 下部の丸角パネル本体 */
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> PanelBorder = nullptr;

	/** @brief パネル内容の絶対配置用キャンバス（腕エリア＋提示エリア） */
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> GuideCanvas = nullptr;

	/** @brief 提示エリアの縦積み（矢印／文案／残り時間） */
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> PromptBox = nullptr;

	/** @brief 破線アーム（奥・目標。原図と同源 alpha の UI マテリアル） */
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UImage> DashedArmImage = nullptr;

	/** @brief 実線アーム（手前・現在手。原図テクスチャ） */
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UImage> SolidArmImage = nullptr;

	/** @brief 方向矢印テキスト（↑／↓のみ。待機中は非表示） */
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ArrowText = nullptr;

	/** @brief 行動提示テキスト */
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PromptText = nullptr;

	/** @brief 残り時間テキスト（上下運動のみ表示） */
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TimerText = nullptr;

	// ==================== 状態キャッシュ ====================

	/** @brief 最後に適用した入力（変化検出と GetLastInput 用） */
	FArmGuideInput LastInput;

	/** @brief 実線アーム brush の適用済みフラグ（アセット未導入時の縮退判定に使用） */
	bool bSolidArmBrushReady = false;

	/** @brief 破線アーム brush の適用済みフラグ */
	bool bDashedArmBrushReady = false;
};
