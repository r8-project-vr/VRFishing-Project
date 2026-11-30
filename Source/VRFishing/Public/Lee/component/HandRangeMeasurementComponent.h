// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Lee/component/ArmTrackerBridgeComponent.h"
#include "Lee/component/HandHeightDetectorComponent.h"
#include "HandRangeMeasurementComponent.generated.h"

/**
 * @brief 手部可動範囲測定のフェーズ。
 * @note 低点探索 → 低点保持 → 高点探索 → 高点保持 → 完了 の一方向。断流・無効サンプルで未完了ラウンドが
 *       破棄され Idle へ戻る（完了済みの結果は破棄されない）。
 */
UENUM(BlueprintType)
enum class EHandRangePhase : uint8
{
	/** 信号待ち（Reset 直後、または未完了ラウンドの破棄後） */
	Idle          UMETA(DisplayName = "待機（信号待ち）"),
	/** 低点探索: 高水位から方向閾値以上の下降を待つ */
	TrackingLow   UMETA(DisplayName = "低点探索"),
	/** 低点保持: 安定窓の計時中 */
	HoldingLow    UMETA(DisplayName = "低点保持"),
	/** 高点探索: 確定低点から方向閾値以上の上昇を待つ */
	TrackingHigh  UMETA(DisplayName = "高点探索"),
	/** 高点保持: 安定窓の計時中 */
	HoldingHigh   UMETA(DisplayName = "高点保持"),
	/** 完了: 結果確定（リセットまで保持） */
	Completed     UMETA(DisplayName = "測定完了")
};

/**
 * @brief 確定した測定結果。単位はすべて 0〜100（パーセント / パーセントポイント）。
 * @note 表示用の 0.0〜1.0 値は FHandRangeSnapshot（…Percent）へ別途出す。混同防止のため本構造体は
 *       「…PercentPoints」で統一する（例: 低点 18% / 高点 76% / 範囲 58pp）。
 */
USTRUCT(BlueprintType)
struct FHandRangeResult
{
	GENERATED_BODY()

	/** @brief 有効な結果か（完了後 true。リセットで false） */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	bool bValid = false;

	/** @brief 低点 [pp]（低点保持窓の相加平均×100） */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	float LowPercentPoints = 0.0f;

	/** @brief 高点 [pp]（高点保持窓の相加平均×100） */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	float HighPercentPoints = 0.0f;

	/** @brief 可動範囲 [pp]（高点 − 低点。必ず 0 以上） */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	float RangePercentPoints = 0.0f;
};

/**
 * @brief 表示側へ渡す読み取り用スナップショット（0.0〜1.0 系）。
 * @note 表示への変換は Pawn 側が行う。本構造体は測定状態の写像のみ。
 */
USTRUCT(BlueprintType)
struct FHandRangeSnapshot
{
	GENERATED_BODY()

	/** @brief 現在のフェーズ */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	EHandRangePhase Phase = EHandRangePhase::Idle;

	/** @brief 直近の処理で鮮度のある有効サンプルを受けたか（false = 信号待ち） */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	bool bSampleValid = false;

	/** @brief センサの現在値（0.0〜1.0）。有効サンプルのたびに更新される表示用の値 */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	float CurrentPercent = 0.0f;

	/** @brief 低点探索の高水位（0.0〜1.0）。低点フェーズ中のみ意味を持つ */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	float HighWaterMarkPercent = 0.0f;

	/**
	 * @brief 低点探索中に手が目盛り下端にある（これ以上下がれないため、少し上げてから下ろすよう促す）。
	 * @note 高水位が下端のままでは方向閾値分の下降が起こり得ない。下端付近の微小値は橋渡しの端点スナップで 0 に揃う
	 */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	bool bAtScaleBottom = false;

	/** @brief 確定済みの低点（0.0〜1.0）。低点保持完了後〜ラウンド破棄まで意味を持つ */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	float LowMeanPercent = 0.0f;

	/** @brief 保持窓の先頭標本（0.0〜1.0）。保持中のみ意味を持つ（破線の目標） */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	float HoldTargetPercent = 0.0f;

	/** @brief 保持窓に入った標本数（重複時刻は数えない） */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	int32 HoldSampleCount = 0;

	/** @brief 保持残り時間 [秒]。保持中のみ意味を持つ（それ以外は 0） */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	float HoldRemainingSeconds = 0.0f;

	/** @brief 確定結果（Phase が Completed のとき有効） */
	UPROPERTY(BlueprintReadOnly, Category = "HandRange")
	FHandRangeResult Result;
};

/**
 * @brief 標本の取得元（取得元の切替検出に使う。純 C++ 列挙・UHT 非対象）。
 * @note 外設（橋渡し＋真のソース時刻）と HandRef 実測（橋渡しが注入していない間のセンサ既定経路）を
 *       跨いで上下限を継がせないため、切替のたびに未完了ラウンドを破棄する。
 */
enum class EHandRangeSampleSource : uint8
{
	/** 信号なし（このフレームは有効サンプル無し） */
	None,
	/** 外設パス（橋渡しが公開した真のソース時刻） */
	Peripheral,
	/** HandRef 実測パス（橋渡し未注入の間のセンサ既定経路。処理時刻をソース時刻として流用） */
	Desktop
};

/**
 * @brief 測定へ投入するサンプル 1 件（純 C++ 構造体・UHT 非対象）。
 * @note Tick はセンサ／橋渡しから本構造体を組み立てて ProcessSample へ渡す。自動テストは決定的な値を
 *       同じ ProcessSample へ直接投入できる（本構造体が測定ロジックへの唯一の入口）。
 */
struct FHandRangeSampleCore
{
	/** 有効サンプルか（false = 信号なし／センサ無効。未完了ラウンドを破棄する） */
	bool bValid = false;

	/** 正規化手位置（HandHeightPercent と同義。0.0〜1.0） */
	float Percent = 0.0f;

	/** ソースサンプルの受信時刻（橋渡しが公開した FPlatformTime::Seconds() 値） */
	double SourceTimestampSec = 0.0;

	/** 処理時刻（FPlatformTime::Seconds() 値。鮮度判定と残り時間表示に使う） */
	double NowSec = 0.0;

	/** 標本の取得元（外設／デスクトップ。切替検出に使う） */
	EHandRangeSampleSource Source = EHandRangeSampleSource::None;
};

/**
 * @brief 手部可動範囲の確定通知。
 * @param Result 確定した結果（bValid=true）
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHandRangeCompleted, const FHandRangeResult&, Result);

/**
 * @brief アームトラッカーの正規化手位置から「低点 → 高点」の可動範囲を測定するコンポーネント。
 * @note データ経路: 橋渡し（角度 → 正規化）→ センサ（HandHeightPercent）→ 本コンポーネント（標本化・判定）。
 *       本コンポーネントはデバイスを読まず、角度の写像にも触れない。Tick 順（橋渡し → センサ → 本コンポーネント）は
 *       ResolveDependencies() が揃える。
 * @note 標本化の規則:
 *       - センサ値は平滑化で毎フレーム動くが、ソース時刻が厳密に増えたときだけ標本に取る。
 *       - 同一時刻（重複）は推進にも平均にも入れない。時刻倒退・断流・無効は未完了ラウンドを破棄する。
 *       - 安定時間はソース時刻の差で測る。保持窓は先頭標本から始まり、窓内の最大最小差が許容を超えたら
 *         その標本で窓を作り直す（破線の目標と進捗を同時に戻す）。
 *       - 完了後は結果を保持し、ResetMeasurement() で新しいラウンドを開始する。
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class VRFISHING_API UHandRangeMeasurementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** @brief コンストラクタ。毎フレームの標本化を有効化する */
	UHandRangeMeasurementComponent();

	// --- UActorComponent overrides ---
	/** @brief 開始処理。参照が未設定なら同じ所有者のセンサ／橋渡しから自動で結び、Tick 順を揃える */
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ==================== 参照 ====================

	/** @brief 手部センサ（HandHeightPercent の供給元。未設定ならオーナーから自動検索） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRange|References")
	TObjectPtr<UHandHeightDetectorComponent> HandDetectorRef;

	/** @brief アームトラッカー橋渡し（ソース時刻の供給元。未設定ならオーナーから自動検索） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRange|References")
	TObjectPtr<UArmTrackerBridgeComponent> ArmBridgeRef;

	// ==================== 設定パラメータ ====================

	/**
	 * @brief 隣接サンプルの断流閾値 [秒]。
	 * @note 標本間のソース時刻差、および処理時刻から直近標本までの経過が、この値を超えたら未完了ラウンドを破棄する
	 *       （ちょうど一致は破棄しない）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRange|Measurement", meta = (ClampMin = "0.01"))
	float StallThresholdSeconds = 0.25f;

	/**
	 * @brief 方向閾値（0.0〜1.0。0.03 = 3pp）。
	 * @note 低点は「高水位 − 標本」、高点は「標本 − 確定低点」がこの値以上で初めて保持を開始する。
	 *       保持中にこの条件を満たせなくなったら保持を放棄して探索へ戻る。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRange|Measurement", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DirectionThreshold = 0.03f;

	/**
	 * @brief 保持窓の極差（最大最小の差）の許容（0.0〜1.0。0.02 = 2pp）。
	 * @note 新標本で極差がこの値を超えたら、その標本を先頭として窓を作り直す（ちょうど一致は許容内）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRange|Measurement", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WindowTolerance = 0.02f;

	/**
	 * @brief 保持に必要な安定時間 [秒]。
	 * @note 窓の先頭標本からのソース時刻差がこの値に達した標本で完了する（ちょうど一致は完了）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRange|Measurement", meta = (ClampMin = "0.0"))
	float HoldSeconds = 2.0f;

	/** @brief Debug 表示を有効にするか */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HandRange|Debug")
	bool bShowDebug = false;

	// ==================== 公開 I/F ====================

	/**
	 * @brief センサ／橋渡しへの参照を解決し、Tick 順（橋渡し → センサ → 本コンポーネント）を揃える。
	 * @return 両方の参照が揃ったか
	 * @note BeginPlay から呼ぶ。参照を後付けで差し替えた場合は呼び直すこと。
	 */
	bool ResolveDependencies();

	/**
	 * @brief 他の Actor が持つセンサ／橋渡しを結び付けて測定を開始する。
	 * @param InDetector 手部センサ（正規化手位置の供給元）
	 * @param InBridge アームトラッカー橋渡し（ソース時刻の供給元）
	 * @return 結び付けに成功したか（片方でも欠けていれば参照を空に戻して false）
	 * @note 両方が未設定の間は Tick で何もしない（結び付いたフレームから標本化する）。
	 *       参照は同じ所有者でなくてもよい（観察 Actor が正式 Pawn のコンポーネントを見る構成）。
	 *       手位置の生成（写像・平滑・手の実測）は参照先の既存コンポーネントが担い、ここでは行わない。
	 */
	bool BindExternalDependencies(UHandHeightDetectorComponent* InDetector, UArmTrackerBridgeComponent* InBridge);

	/**
	 * @brief サンプル 1 件を投入して測定を進める（測定ロジックの唯一の入口・純 C++）。
	 * @param InSample 投入サンプル。bValid=false は「信号なし」として未完了ラウンドを破棄する
	 * @note World に依存しない。Tick はセンサ値を本入口へ渡すだけなので、自動テストは同じ経路で
	 *       実際の測定ロジックを実行できる。呼び出し側は NowSec に処理時刻を渡すこと。
	 */
	void ProcessSample(const FHandRangeSampleCore& InSample);

	/**
	 * @brief 読み取り用スナップショットを取得する。
	 * @note 保持残り時間は完了判定と同じ時計（受け入れ済み標本のソース時刻）で出す。表示側は毎フレーム呼ぶ想定。
	 */
	UFUNCTION(BlueprintPure, Category = "HandRange")
	FHandRangeSnapshot GetSnapshot() const;

	/** @brief 確定結果を取得する（未完了／リセット後は bValid=false） */
	UFUNCTION(BlueprintPure, Category = "HandRange")
	FHandRangeResult GetResult() const { return Result; }

	/**
	 * @brief 測定を最初からやり直す（結果と未完了ラウンドを消去し、次の有効サンプルから新しいラウンドを開始する）。
	 * @note 重測定の入口。参照・設定パラメータは保持する。
	 */
	UFUNCTION(BlueprintCallable, Category = "HandRange")
	void ResetMeasurement();

	/** @brief 高点保持の完了時に一度だけ発火する（結果の確定値を渡す） */
	UPROPERTY(BlueprintAssignable, Category = "HandRange")
	FOnHandRangeCompleted OnHandRangeCompleted;

private:
	/** @brief センサ／橋渡しから現フレームのサンプルを組み立てる（Tick 専用） */
	bool ReadSensorSample(FHandRangeSampleCore& OutSample) const;

	/**
	 * @brief 未完了ラウンドを破棄して Idle へ戻す（完了済みラウンドは結果ごと保持する）。
	 * @param InReason 破棄の理由（ログ用。破棄が実際に起こったときだけ出力される）
	 */
	void ClearRound(const TCHAR* InReason);

	/** @brief 進行状態（フェーズ・高水位・確定低点・並び替え基準・保持窓）を無条件に初期化して Idle へ戻す */
	void ResetProgress();

	/** @brief 有効サンプル 1 件で新しいラウンドを開始する（低点探索・高水位 = 当該標本） */
	void BeginRound(float InPercent);

	/** @brief 保持窓を空にする */
	void ResetWindow();

	/**
	 * @brief 保持窓を当該標本のみで作り直す（破線の目標・進捗もこの標本へ揃う）。
	 * @param InSourceTimestampSec 当該標本のソース時刻（保持時間の起点）
	 * @param InPercent 当該標本の値
	 */
	void StartWindow(double InSourceTimestampSec, float InPercent);

	/**
	 * @brief 標本を保持窓へ入れる。極差が許容を超える場合は当該標本で窓を作り直す。
	 * @return 窓を作り直したか
	 */
	bool AddToWindow(const FHandRangeSampleCore& InSample);

	/** @brief 低点側の方向閾値を満たすか（高水位 − 標本 ≧ 方向閾値） */
	bool PassesLowDirectionGate(float InPercent) const;

	/** @brief 高点側の方向閾値を満たすか（標本 − 確定低点 ≧ 方向閾値） */
	bool PassesHighDirectionGate(float InPercent) const;

	/** @brief 保持時間が足りたか（窓先頭からのソース時刻差 ≧ HoldSeconds） */
	bool IsHoldElapsed(double InSourceTimestampSec) const;

	/** @brief フェーズ別の標本処理（並び替えを通った標本のみ来る） */
	void ProcessOrderedSample(const FHandRangeSampleCore& InSample);

	/** @brief 低点保持の完了処理（窓の相加平均を確定低点へ入れ、高点探索へ進む） */
	void CompleteLowHold();

	/** @brief 高点保持の完了処理（結果を確定して完了を通知する） */
	void CompleteHighHold();

	/** @brief 現在保持中か（低点／高点のどちらか） */
	bool IsHolding() const;

	// ==================== 判定に使う実効値（ProcessSample の先頭で設定から毎回解決） ====================

	/** @brief 断流閾値 [秒] */
	double StallThreshold = 0.25;

	/** @brief 方向閾値 */
	double DirectionGate = 0.03;

	/** @brief 保持窓の極差許容 */
	double Tolerance = 0.02;

	/** @brief 必要保持時間 [秒] */
	double HoldDuration = 2.0;

	// ==================== 進行状態 ====================

	/** @brief 現在のフェーズ */
	EHandRangePhase Phase = EHandRangePhase::Idle;

	/** @brief 低点探索の高水位（ラウンド内の最大標本） */
	float HighWaterMark = 0.0f;

	/** @brief 確定低点（低点保持完了後に有効） */
	float LowMean = 0.0f;
	bool bHasLowMean = false;

	/** @brief 直近の処理で鮮度のある有効サンプルを受けたか */
	bool bLastSampleValid = false;

	/** @brief センサの現在値（表示用。有効サンプルのたびに更新） */
	float CurrentPercent = 0.0f;

	/** @brief 受け入れ済みの直近標本のソース時刻（並び替えの基準。重複では更新しない） */
	double LastSampleTimestampSec = 0.0;
	bool bHasLastSample = false;

	/** @brief 直近の標本取得元（外設⇔デスクトップの切替検出用） */
	EHandRangeSampleSource LastSource = EHandRangeSampleSource::None;

	// ==================== 保持窓 ====================

	/** @brief 窓の先頭標本のソース時刻（保持時間の起点） */
	double WindowStartTimestampSec = 0.0;

	/** @brief 窓の先頭標本の値（破線の目標） */
	float WindowFirstPercent = 0.0f;

	/** @brief 窓内の最小値・最大値 */
	float WindowMin = 0.0f;
	float WindowMax = 0.0f;

	/** @brief 窓内の合計（平均算出用・倍精度で蓄積） */
	double WindowSum = 0.0;

	/** @brief 窓内の標本数 */
	int32 WindowCount = 0;

	// ==================== 結果 ====================

	/** @brief 確定結果（完了で設定。リセットで消去。ラウンド破棄では触らない） */
	FHandRangeResult Result;
};
