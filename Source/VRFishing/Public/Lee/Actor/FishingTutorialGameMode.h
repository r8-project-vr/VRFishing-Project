// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "InputAction.h"
#include "Lee/component/FishingStateHandUpDown.h"
#include "Lee/component/HandHeightDetectorComponent.h"
#include "Lee/widget/FishingTutorialPanelWidget.h"
#include "FishingTutorialGameMode.generated.h"

class APlayerController;
class AFishingTutorialPanelActor;
class UAudioComponent;
class UEnhancedInputComponent;
class UFishingCatchingStateComponent;
class UFishingReadyStateComponent;
class UFishingReelStateComponent;
class UFishingStateManagerComponent;
class UFishingStateHandUpDown;
class UFishingTutorialPanelWidget;
class UHandHeightDetectorComponent;
class UArmTrackerBridgeComponent;
class UBicycleBridgeComponent;
class UInputAction;
class USceneComponent;
class UWidgetComponent;

/** @brief 全段完了時に 1 回だけ発火する（メニュー接続など外部処理用。再練習で再び完了すれば再発火する） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTutorialCompleted);

/** @brief チュートリアル全体の進行フェーズ（切替はすべて Tick で行う。デリゲートは記録のみ） */
enum class ETutorialPhase : uint8
{
	/** 正式 Pawn の生成・所有とコンポーネント発見を待つ */
	WaitingPawn,

	/** Pawn は見つかったが必要なコンポーネントが欠けている（診断ログは 1 回のみ。進行停止） */
	BindingFailed,

	/** 各段の見本（実際のステートは非アクティブ。見本が全部終わってから練習へ進む） */
	SegmentIntro,

	/** 当該段の実ステートをアクティブ化した練習（成否の主導はチュートリアル側） */
	SegmentPractice,

	/** 通過後の 1 秒提示（ステートはアクティブのまま。切替は保持完了時にまとめて行う） */
	SegmentPassed,

	/** 全段完了（完成ページ。R／A ボタンでのみ再練習） */
	Completed
};

/** @brief 練習段（正式の先頭 4 状態と 1:1 対応。Result には進まない） */
enum class ETutorialSegment : uint8
{
	Ready = 0,
	HandUpDown = 1,
	Reel = 2,
	Catching = 3,
	COUNT = 4
};

/** @brief レベル URL の TutorialDesktop 指定の解釈（入力モードは束縛完了時に 1 回だけ確定する） */
enum class ETutorialModePreference : uint8
{
	/** URL 未指定・その他の値。立体描画または有線実接続で実機／デスクトップを自動判定する */
	Auto,

	/** TutorialDesktop=1。デスクトップ練習モードへ強制する */
	ForceDesktop,

	/** TutorialDesktop=0。実機モードへ強制する（非立体環境でもデバイス接続前に実機を選べる） */
	ForceDevice
};

/** @brief リール練習での直近の速度分類（提示と連続数の管理用。デリゲートで記録し Tick で読む） */
enum class ETutorialReelClass : uint8
{
	/** まだ判定読みが無い（または停止で消した） */
	None,
	Good,
	TooSlow,
	TooFast
};

/** @brief 上下練習での矢印に対する手の位置関係（矯正提示の状態機。移動中だけ判定する） */
enum class ETutorialGuideLag : uint8
{
	/** 矢印に追いついている（待ち状態も含む） */
	None,
	/** 矢印より遅れている */
	Behind,
	/** 矢印より先に行っている */
	Ahead
};

/**
 * @brief チュートリアルの表示文案一式（日本語の既定値。GameMode の Class Defaults で上書きできる）。
 * @note すべて FText で、NSLOCTEXT によりローカライズの収集対象になる。実行時にファイルは読まない
 */
USTRUCT(BlueprintType)
struct FTutorialPromptTexts
{
	GENERATED_BODY()

	/** @brief 日本語の既定値を設定する */
	FTutorialPromptTexts();

	// ---- 共通 ----

	/** @brief 見本の見出し（おてほんを みよう） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText Demo;

	/** @brief 練習開始の見出し（きみの ばん！） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText Practice;

	/** @brief 見本中に右肩へ出すバッジの文字（おてほん） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText DemoBadge;

	/** @brief 練習中に右肩へ出すバッジの文字（きみの ばん） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText PracticeBadge;

	/** @brief 通過の見出し（できた！） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText Passed;

	/** @brief 腕センサーの待機（うでの センサーを たしかめてね。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText ArmDeviceWait;

	/** @brief 自転車の待機（じてんしゃが つながっているか たしかめてね。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText BicycleDeviceWait;

	/** @brief 完了（つりの れんしゅうが おわったよ！） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText Completed;

	/** @brief 再練習の説明（デスクトップ：R キー） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText ReplayDesktop;

	/** @brief 再練習の説明（ヘッドセット：みぎの A ボタン） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Common")
	FText ReplayHeadset;

	// ---- 準備 ----

	/** @brief 段タイトル */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Ready")
	FText ReadyTitle;

	/** @brief 見本の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Ready")
	FText ReadyDemo;

	/** @brief 練習の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Ready")
	FText ReadyPractice;

	/** @brief 保持中の見出し（{Seconds} が残り秒に置き換わる） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Ready")
	FText ReadyHold;

	/** @brief 保持が途切れたときの見出し */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Ready")
	FText ReadyHoldInterrupted;

	/** @brief 通過後の次の段の予告 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Ready")
	FText ReadyNext;

	// ---- 上下運動 ----

	/** @brief 段タイトル */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownTitle;

	/** @brief 見本の説明（破線＝矢印の動きに合わせる言い方。はせんに あわせて、てを あげて おろすよ。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownDemo;

	/** @brief 練習の説明（はせんに あわせて、てを あげて おろそう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownPractice;

	/** @brief まず下端へ下ろす促し */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownStartLow;

	/** @brief 上昇中の案内（はせんに あわせて、てを あげよう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownRise;

	/** @brief 下降中の案内（はせんに あわせて、てを おろそう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownLower;

	/** @brief 上端で待っているときの案内 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownUpperTarget;

	/** @brief 下端で待っているときの案内 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownLowerTarget;

	/** @brief 矯正カードの見出し（矢印に遅れているとき・先に行っているときで共用。はせんに あわせよう。2026-12-01 追加） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownMatchGuide;

	/** @brief 矯正カードの説明文: 矢印（破線）に遅れているとき（すこし はやく てを うごかそう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownBehindGuide;

	/** @brief 矯正カードの説明文: 矢印（破線）より先に行っているとき（すこし ゆっくり てを うごかそう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownAheadOfGuide;

	/** @brief 通過後の次の段の予告 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|HandUpDown")
	FText HandUpDownNext;

	// ---- ペダル ----

	/** @brief 段タイトル */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelTitle;

	/** @brief 回転計の下のラベル（はやさ） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelGaugeLabel;

	/** @brief 見本の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelDemo;

	/** @brief 練習の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelPractice;

	/** @brief こぎ始めの促し */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelStart;

	/** @brief 速度を測っている間 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelMeasuring;

	/** @brief 適正に乗ったときの見出し（その はやさで！） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelKeepSpeedTitle;

	/** @brief 適正に乗ったときの説明（もう ひとまわし しよう。） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelKeepSpeed;

	/** @brief 遅すぎの矯正 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelTooSlow;

	/** @brief 速すぎの矯正 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelTooFast;

	/** @brief 逆回転の矯正 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelReverse;

	/** @brief 止まったとき */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelStopped;

	/** @brief 通過後の次の段の予告 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Reel")
	FText ReelNext;

	// ---- つりあげ ----

	/** @brief 段タイトル */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Catching")
	FText CatchingTitle;

	/** @brief 見本の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Catching")
	FText CatchingDemo;

	/** @brief 練習の説明 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Catching")
	FText CatchingPractice;

	/** @brief 目標より上に手があるとき（いったん下ろしてから） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tutorial|Texts|Catching")
	FText CatchingLowerToStart;
};

/**
 * @brief 動作チュートリアル専用の GameMode（本編 AFishingGameModeBase とは継承関係を持たない）。
 * @note 既定 Pawn は正式の BP_XRPawn を硬参照で指定し、生成・所有はエンジン標準のログイン手順に任せる。
 *       この GameMode が使われた世界では VRPawn の自動推進・竿の生成・効果音監視が各クラス側で
 *       抑止され、運動ステートは SetTutorialPractice(true) で計時と時間完了だけを止める。
 *
 *       進行は 4 段（Ready → HandUpDown → Reel → Catching）の固定順。各段は
 *       Intro（ステート非アクティブ＋画面の見本）→ Practice（実ステート 1 つだけを有効化）→
 *       Passed（1 秒提示）→ 次段。Result には進まず魚も出ない。
 *
 *       切替はすべて Tick で行い、デリゲート（状態完了・RPM）はフラグと分類の記録だけに使う
 *       （同期放送の中で ChangeState しない）。デスクトップ練習（TutorialDesktop=1）のときは
 *       マウス＋ホイール、実機モードでは正式の腕サンプルと自転車の完走周期イベント経路をそのまま使う
 *       （自転車のイベント列を本クラスが取り出すことはない。状態は複写 API のみで読む）。
 */
UCLASS()
class VRFISHING_API AFishingTutorialGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	/** @brief コンストラクタ。既定 Pawn・パネル・音源・再練習入力を硬参照で設定し Actor Tick を有効化する */
	AFishingTutorialGameMode();

	/** @brief 毎フレーム処理。Pawn 待ち → 段進行（Intro／Practice／Passed）→ パネルの動き、の順に進める */
	virtual void Tick(float DeltaSeconds) override;

	/** @brief 終了処理。ステート・購読・入力・音・パネルを解除する（データ系サブシステムには触れない） */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * @brief デスクトップ入力（キーボード／マウス）でチュートリアルを進めるモードか。
	 * @return URL TutorialDesktop=1 なら true、=0 なら false、未指定・その他は束縛時の自動判定結果
	 * @note チュートリアル世界の Pawn（VRPawn::InjectReelWheelInput の受理判定など）から参照される
	 *       読み取り専用の値。確定は束縛完了時の 1 回だけ
	 */
	bool IsDesktopInput() const { return bDesktopInput; }

	/**
	 * @brief 指定した世界がチュートリアル GameMode の世界かを判定する共通ヘルパ。
	 * @param InWorld 対象の世界（null 許容）
	 * @return AuthGameMode が本クラス（または派生）なら true。本編・タイトル・測定レベルでは false
	 */
	static bool IsTutorialWorld(const UWorld* InWorld);

	/** @brief 全段完了時に 1 回だけ発火する（完成ページを出した時点。同期放送の中ではなく Tick から放送する） */
	UPROPERTY(BlueprintAssignable, Category = "Tutorial|Events")
	FOnTutorialCompleted OnTutorialCompleted;

protected:
	/**
	 * @brief 世界初期化時にレベル URL オプションを解析する。
	 * @note TutorialDesktop の値を 3 値で覚えるだけ。入力モードの確定は束縛完了時の ResolveInputMode。
	 *       第 3 引数は基底クラスの署名どおり FString& ErrorMessage
	 */
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

private:
	// ==================== 進行制御 ====================

	/** @brief 正式 Pawn の所有と全コンポーネントの発見を待ち、揃ったら束縛・パネル・音を準備する */
	void TryBindTutorial();

	/** @brief 入力モードを束縛完了時に 1 回だけ確定する（パネル・音の準備前に呼ぶ） */
	void ResolveInputMode();

	/** @brief 状態完了デリゲートと Reel の RPM 通知を購読する */
	void BindStateDelegates();

	/** @brief 進行に使った全購読を解除する（EndPlay で呼ぶ） */
	void UnbindAll();

	/** @brief 実機（VR＋有線デバイス）モードか。デスクトップ練習モードの反対 */
	bool IsDeviceMode() const;

	/** @brief 指定段の Intro を始める（ステートを空にし、段の見本を画面へ出す） */
	void BeginIntro(ETutorialSegment InSegment);

	/** @brief Intro の 1 フレーム。見本を進めてパネルへ映し、見本が全部終わったら練習へ進む */
	void UpdateSegmentIntro(float DeltaSeconds);

	/** @brief 見本の内部状態を段の開始位置へ戻す */
	void ResetDemoState();

	/** @brief 見本の 1 フレーム分を進める（値はメンバへ置く。パネルへの反映は UpdateSegmentIntro が行う） */
	void AdvanceDemo(float DeltaSeconds);

	/** @brief 当該段の実ステート 1 つだけをアクティブ化し、段ごとの観察状態を初期化する（Practice と再入の共通部） */
	void ActivateSegmentState();

	/** @brief 練習を始める（ステートの有効化＋「きみの ばん」の提示と音） */
	void StartPractice();

	/** @brief 練習の 1 フレーム。デバイス監視 → 遅延再入 → 通過要求 → 段ごとの観察 → 表示反映 の固定順 */
	void UpdateSegmentPractice(float DeltaSeconds);

	/**
	 * @brief 実機モードで当該段のデバイスを監視する。
	 * @return 利用可能か。利用不可の間は状態を止め、復帰した瞬間に bNeedRestartPractice を立てる
	 * @note 自転車は握手（接続状態）だけで判定する。静止では運動フレームが来ないため、
	 *       フレームの有無は切断扱いにしない（静止は「こぎ初め」の提示で扱う）
	 */
	bool UpdateDeviceGate();

	/** @brief 現在段の練習を黙ってやり直す（見本も「きみの ばん」も再生しない。正式の失敗・停止・デバイス回復用） */
	void RestartPracticeState();

	/** @brief 通過処理。通過音と「できた」の提示を始める（状態は提示の間アクティブのまま） */
	void PassSegment();

	/** @brief 通過後の提示の 1 フレーム。保持時間が来たら状態を空にして次へ進む */
	void UpdateSegmentPassed(float DeltaSeconds);

	/** @brief 全段完了。完成ページを出し、完了イベントを 1 回だけ放送する */
	void CompleteTutorial();

	/** @brief 完成ページからの全再練習（状態・進度・音・パネルを初期化して最初の段へ戻す） */
	void RestartTutorial();

	// ==================== 段ごとの観察（フラグとカードの指定だけ。切替は行わない） ====================

	/** @brief Ready 練習：正式の保持計時から残り秒のカードを出す */
	void ObserveReadyPractice();

	/**
	 * @brief 上下練習：矢印の折り返しを観察して往復達成を判定し、矯正（カード）を決める。
	 * @note 遅れ・先行の矯正だけは練習の最初の提示時間より早く出す（2026-12-01）。通常の案内と
	 *       通過の切替は今までどおり PracticeCardHoldSeconds を満たしてから
	 */
	void ObserveHandUpDownPractice();

	/**
	 * @brief 上下練習：移動中の手と矢印の位置関係（遅れ・先行）を更新する。
	 * @param InArrowState 現在の矢印状態
	 * @param InArrowPosition 現在の矢印位置
	 * @param InHandPercent 現在の手の高さ
	 * @note 状態が変わった瞬間だけ矯正音を鳴らし、矢印バッジを案内の動く向きへ一度だけ軽く押す。
	 *       同じ状態が続いている間は繰り返さない。待ち状態・揃ったときは矯正を消す
	 */
	void UpdateGuideLag(EFishArrowState InArrowState, float InArrowPosition, float InHandPercent);

	/** @brief 上下練習の矯正を消す。矢印との位置関係をなしに戻し、パネルの矢印バッジを軽押しの途中でも元位置へ戻す（2026-12-01 追加） */
	void ClearGuideLag();

	/** @brief 上下練習の矯正をカードへ出す（見出しは共用、説明文で遅れている／先に行っているを分ける。2026-12-01 追加） */
	void PushHandUpDownCorrectionCard();

	/** @brief リール練習：入力の有無・停止・逆回転を観察し、速度の分類と合わせてカードを 1 箇所で決める */
	void ObserveReelPractice();

	/** @brief リール段のペダル機体の回転入力を確定して渡す（実機＝運動状態の複写・デスクトップ＝実入力の時刻と直近の読み。2026-12-01 追加） */
	void UpdatePedalTrainerInput();

	/** @brief つりあげ練習：下ろしが済んだかを見てカードと矢印を出す */
	void ObserveCatchingPractice();

	// ==================== 表示 ====================

	/** @brief 段の見本・練習をパネルへ反映する（腕・目標・回転計・連続達成ドット） */
	void ApplyStageDisplay();

	/** @brief 現在段の練習の説明文を返す（デスクトップ／実機の言い分けは廃止済み） */
	FText ResolvePracticeText() const;

	/**
	 * @brief 保持の残り秒を「あと N びょう」の文案へ整形する。
	 * @param InRemainingSeconds 残り秒（切上げ。0 以下は 1 として表示する）
	 */
	FText FormatHoldSeconds(float InRemainingSeconds) const;

	/** @brief 現在段の「きみの ばん」カードを出す（円点を散開させ音を鳴らす） */
	void ShowPracticeCard();

	/** @brief デバイス待機のカードを出す（段に応じて腕／自転車の文言） */
	void ShowDeviceWaitCard();

	/**
	 * @brief カードをパネルへ渡す（GameMode 内でカードを指定するときは必ずここを通す）
	 * @param InCardKey カードの識別子（同じ間は出現アニメを再生しない）
	 * @param InHeadline 見出し
	 * @param InSubtitle 説明文
	 * @param InTone 見出しの色分け
	 * @param bInBurst 出現時に円点を散開させるか
	 */
	void PushCard(const TCHAR* InCardKey, const FText& InHeadline, const FText& InSubtitle, ETutorialPromptTone InTone, bool bInBurst = false);

	// ==================== 入力（完成ページの再練習のみ） ====================

	/** @brief R キーと IA_DebugTitleConfirm（A ボタン）を所有 PlayerController へ積む（入力は消費しない） */
	void SetupRestartInput(APlayerController* InPlayerController);

	/** @brief 自分で積んだ再練習入力だけを外す（正式 Pawn の入力スタックには触らない） */
	void ReleaseRestartInput();

	/** @brief A ボタン（IA_DebugTitleConfirm）押下。完成ページのときだけ再練習する */
	UFUNCTION()
	void HandleRestartAction(const FInputActionInstance& Instance);

	/** @brief キーボード R 押下。完成ページのときだけ再練習する */
	UFUNCTION()
	void HandleRestartKey();

	// ==================== パネル・音 ====================

	/**
	 * @brief レベルに置かれたチュートリアル パネル Actor の中から使う 1 つを選ぶ（2026-12-02 追加）。
	 * @param InCameraLocation 基準になるカメラ位置（最近優先の距離判定に使う）
	 * @return 選んだ Actor。候補が無ければ null（呼び出し側は従来のカメラ相対配置へ戻る）
	 * @note 規則：bEnabledForTutorial が On のものだけを候補にする → PreferredPanelActorId が None でなければ
	 *       同じ PanelId の 1 つ → どれも該当しなければカメラに最も近い 1 つ（同距離は名前順）。
	 *       候補が 2 つ以上のときは全候補（名前・PanelId・位置・距離）と選択規則を Warning で 1 回出す
	 */
	AFishingTutorialPanelActor* FindLevelPanelActor(const FVector& InCameraLocation);

	/**
	 * @brief パネルを用意する。レベルに AFishingTutorialPanelActor があればそれ（Transform・描画寸法・明るさはレベルの値）へ
	 *        PanelWidgetClass から生成した Widget を載せ、無ければ従来どおりカメラの正面へ配置する
	 */
	void SetupPanel(APlayerController* InPlayerController);

	/** @brief BGM（ループ・低音量）と短音（同時に 1 本だけ）の 2D AudioComponent を用意して BGM を鳴らす */
	void SetupAudio();

	/**
	 * @brief 短音を鳴らす（1 本だけ・矯正音は最小間隔、固定の提示音と通過音は割り込み可）。
	 * @param InCue 音源（null は無音で無視）
	 * @param bInterrupt 真なら最小間隔を無視して割り込む（見本開始・練習開始・最初の速度適正・通過音）
	 * @param InVolumeMultiplier 音量倍率（音源ごとに既定値が異なる）
	 * @note 矯正音（遅すぎ／速すぎ）は呼び出し側が「状態が変わったとき」に限って呼ぶ前提。
	 *       鳴らした瞬間に BGM を一瞬だけ下げる（提示と音と文字が同じ更新で揃う）
	 */
	void PlayCue(USoundBase* InCue, bool bInterrupt, float InVolumeMultiplier = 1.0f);

	/** @brief 音コンポーネントを停止して破棄する（EndPlay／再練習の共通後始末） */
	void ShutdownAudio(bool bDestroyComponents);

	// ==================== 正式コンポーネントの実値の読み取り ====================

	/** @brief Ready の実閾値（RequiredDownPercent）を反射で読む（失敗時は既定値 0.2 へフォールバック） */
	float ReadReadyRequiredDownPercent() const;

	/** @brief つりあげの実閾値（RequiredUpDistance）を腕ガイドの高さ割合（0.0〜1.0）へ換算して返す */
	float ResolveCatchingTargetPercent() const;

	/**
	 * @brief リールの実判定が使う閾値を確定する（表示・分類・見本のすべてこの値を使う）。
	 * @param OutMinRPM 遅すぎ閾値
	 * @param OutMaxRPM 速すぎ閾値
	 * @note 判定が実際に渡した値（LastApplied）を最優先し、未入力の間は入力モード側の閾値
	 *       （デスクトップ＝ホイール／実機＝スティック）を使う
	 */
	void ResolveReelThresholds(float& OutMinRPM, float& OutMaxRPM) const;

	// ==================== デリゲート ハンドラ（記録のみ。ChangeState しない） ====================

	/** @brief Ready 完了（成功のみ飛ぶ） */
	UFUNCTION()
	void HandleReadyCompleted(bool bIsSuccess);

	/** @brief 上下運動完了（練習では失敗は飛ばない。飛んだら通過として扱う） */
	UFUNCTION()
	void HandleHandUpDownCompleted(bool bIsSuccess);

	/** @brief リール完了（失敗＝停止検知・連続ミス。練習を黙ってやり直す） */
	UFUNCTION()
	void HandleReelCompleted(bool bIsSuccess);

	/** @brief つりあげ完了（成功のみ飛ぶ） */
	UFUNCTION()
	void HandleCatchingCompleted(bool bIsSuccess);

	/** @brief Reel の実 RPM 通知。実判定値と共通分類で連続 Good を数え、分類の変化だけ矯正音を鳴らす */
	UFUNCTION()
	void HandleReelRPM(float NewRPM);

private:
	// ==================== 進行状態 ====================

	/** @brief 現在のフェーズ（切替は Tick のみ） */
	ETutorialPhase Phase = ETutorialPhase::WaitingPawn;

	/** @brief 現在の練習段 */
	ETutorialSegment Segment = ETutorialSegment::Ready;

	/** @brief 現在フェーズの経過秒 */
	float PhaseElapsedSeconds = 0.0f;

	/** @brief デリゲート束縛済みか */
	bool bBound = false;

	/** @brief コンポーネント欠けの診断ログを出力済みか */
	bool bDiagnosisLogged = false;

	/** @brief 通過要求（デリゲートや観察が立てる。Tick が消費する） */
	bool bSegmentPassedRequest = false;

	/** @brief 現在段の通過確定（通過後の再放送を無視するための止め） */
	bool bSegmentPassed = false;

	/** @brief 現在段の練習の黙りのやり直し要求（Tick が同じ段を有効化し直す） */
	bool bNeedRestartPractice = false;

	/** @brief 完了イベントをこの回で放送済みか（1 回だけ放つための止め） */
	bool bCompletionNotified = false;

	// ==================== 見本の内部状態 ====================

	/** @brief 見本が全部終わったか */
	bool bDemoFinished = false;

	/** @brief 見本が全部終わった時点の経過秒（未了は負） */
	float DemoFinishedAtSeconds = -1.0f;

	/** @brief 見本開始の音をこの段で鳴らし済みか（動きが始まる瞬間に 1 回だけ） */
	bool bDemoStartCuePlayed = false;

	/** @brief 見本の腕の位置（0.0=下端 〜 1.0=上端。上下運動では矢印位置） */
	float DemoArmPercent = 0.0f;

	/** @brief 見本の矢印状態（上下運動のみ。正式と同じ共用更新を使う） */
	EFishArrowState DemoArrowState = EFishArrowState::MovingUp;

	/** @brief 見本の矢印が端に到達した回数（2 回で 1 往復） */
	int32 DemoEndCount = 0;

	/** @brief 見本の回転計の針の値 [RPM] */
	float DemoGaugeRPM = 0.0f;

	/** @brief 見本の回転計が有効表示か（針が動いている間） */
	bool bDemoGaugeActive = false;

	/** @brief 見本で適正に達した回数（連続達成ドットにそのまま出す） */
	int32 DemoGoodCount = 0;

	// ==================== 段ごとの観察状態 ====================

	/** @brief Ready: 前フレームに保持中だったか（途切れ検出用） */
	bool bReadyWasHolding = false;

	/** @brief 上下: 上端での折り返しを通過済みか */
	bool bTopTurnPassed = false;

	/** @brief 上下: 前フレームに観察した矢印状態 */
	EFishArrowState LastObservedArrowState = EFishArrowState::MovingUp;

	/** @brief 上下: 矢印に対する手の位置関係 */
	ETutorialGuideLag GuideLag = ETutorialGuideLag::None;

	/** @brief リール: 連続 Good の回数 */
	int32 ConsecutiveGoodRPM = 0;

	/** @brief リール: OnRPMCalculated の直近の読み [RPM]（ペダル機体の表示に使う。判定には使わない・2026-12-01 追加） */
	float LastObservedReelRPM = 0.0f;

	/** @brief リール: 直近の読みが存在するか（false の間＝最初の 1 回転は保守の中低速で見せる・2026-12-01 追加） */
	bool bHasObservedReelRPM = false;

	/** @brief リール: 直近の速度分類（次の読みまで保持。停止で消す） */
	ETutorialReelClass ReelClass = ETutorialReelClass::None;

	/** @brief リール: 回転入力が始まったか（再入のたびに false へ戻る） */
	bool bReelInputBegun = false;

	/** @brief リール: 停止して基線をやり直した直後か（次の入力まで「もういちど」の提示を保つ） */
	bool bReelStoppedPending = false;

	/** @brief リール: 新鮮な方向状態が逆回転を示しているか（運動フレームが新しい間だけ有効） */
	bool bReelReverseActive = false;

	/** @brief リール: 最初の速度適正の音を鳴らし済みか（練習のやり直しでも鳴らし直さない） */
	bool bFirstGoodCuePlayed = false;

	/** @brief リール: 最後の回転入力の時刻（GetTimeSeconds 軸） */
	double LastReelActivityGameTime = 0.0;

	/** @brief つりあげ: 「いったん下ろして」の促しを出したか（下ろしが済んだら「きみの ばん」を出し直す） */
	bool bCatchingLowerPrompted = false;

	/** @brief 腕サンプルの途切れで待機中か（回復したら同じ段をやり直す） */
	bool bArmSampleWaiting = false;

	/** @brief 自転車が未接続で待機中か（回復したら同じ段をやり直す） */
	bool bBikeOfflineWaiting = false;

	// ==================== 正式 Pawn 側コンポーネント（束縛後に設定。GC 保護） ====================

	/** @brief ステートマシンマネージャー */
	UPROPERTY()
	TObjectPtr<UFishingStateManagerComponent> StateManagerRef = nullptr;

	/** @brief 常駐センサ */
	UPROPERTY()
	TObjectPtr<UHandHeightDetectorComponent> DetectorRef = nullptr;

	/** @brief 準備ステート */
	UPROPERTY()
	TObjectPtr<UFishingReadyStateComponent> ReadyRef = nullptr;

	/** @brief 上下運動プレイステート */
	UPROPERTY()
	TObjectPtr<UFishingStateHandUpDown> HandUpDownRef = nullptr;

	/** @brief リールステート */
	UPROPERTY()
	TObjectPtr<UFishingReelStateComponent> ReelRef = nullptr;

	/** @brief つりあげステート */
	UPROPERTY()
	TObjectPtr<UFishingCatchingStateComponent> CatchingRef = nullptr;

	/** @brief アームトラッカー橋渡し（デスクトップでは停止する） */
	UPROPERTY()
	TObjectPtr<UArmTrackerBridgeComponent> ArmBridgeRef = nullptr;

	/** @brief 自転車橋渡し（デスクトップでは停止する） */
	UPROPERTY()
	TObjectPtr<UBicycleBridgeComponent> BikeBridgeRef = nullptr;

	// ==================== 世界空間パネル ====================

	/** @brief パネル配置の基準ルート */
	UPROPERTY(VisibleAnywhere, Category = "Tutorial|Panel")
	TObjectPtr<USceneComponent> PanelRoot = nullptr;

	/** @brief 世界空間パネル */
	UPROPERTY(VisibleAnywhere, Category = "Tutorial|Panel")
	TObjectPtr<UWidgetComponent> TutorialPanel = nullptr;

	/** @brief パネルへ渡したチュートリアル Widget */
	UPROPERTY(Transient)
	TObjectPtr<UFishingTutorialPanelWidget> PanelWidget = nullptr;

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

	/** @brief 今回使ったレベル側のパネル Actor（EndPlay で Widget を外すため。null＝従来のカメラ相対配置） */
	UPROPERTY(Transient)
	TObjectPtr<AFishingTutorialPanelActor> LevelPanelActorRef = nullptr;

	// ==================== 文案 ====================

	/** @brief 表示文案一式（日本語の既定値。子 Blueprint の Class Defaults で上書きできる） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tutorial|Texts", meta = (AllowPrivateAccess = "true"))
	FTutorialPromptTexts Texts;

	// ==================== 進行パラメータ ====================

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

	// ==================== 見本の速度 ====================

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

	// ==================== 音 ====================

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

	/** @brief BGM コンポーネント（2D・ループ資産に任せる） */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BgmComponent = nullptr;

	/** @brief 短音コンポーネント（同時に 1 本だけ。通過音が割り込む） */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CueComponent = nullptr;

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

	/** @brief BGM を下げている残り秒（Tick で戻す） */
	float BgmDuckRemainingSeconds = 0.0f;

	/** @brief 前回の短音開始時刻（FPlatformTime::Seconds() 軸。矯正音の最小間隔に使う） */
	double LastCueStartPlatformSec = -1.0e9;

	// ==================== 再練習入力 ====================

	/** @brief 再練習用アクション。既定で IA_DebugTitleConfirm（A ボタン）を読み込む */
	UPROPERTY(EditDefaultsOnly, Category = "Tutorial|Input")
	TObjectPtr<UInputAction> RestartAction = nullptr;

	/** @brief 再練習だけを束ねた入力コンポーネント */
	UPROPERTY(Transient)
	TObjectPtr<UEnhancedInputComponent> TutorialInputComponent = nullptr;

	/** @brief 再練習入力を積んだ PlayerController（二重積み防止と終了時の解除用） */
	TWeakObjectPtr<APlayerController> RestartInputBoundWith;

	// ==================== 入力モード ====================

	/** @brief デスクトップ入力モード（IsDesktopInput 参照。束縛完了時に ResolveInputMode が確定させる） */
	bool bDesktopInput = false;

	/** @brief URL の TutorialDesktop 指定（3 値。InitGame で解析し、束縛時に ResolveInputMode が消費する） */
	ETutorialModePreference ModePreference = ETutorialModePreference::Auto;
};
