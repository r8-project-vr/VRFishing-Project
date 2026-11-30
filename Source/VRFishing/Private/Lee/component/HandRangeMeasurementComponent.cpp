// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/component/HandRangeMeasurementComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "VRFishingLog.h"

namespace
{
	/**
	 * @brief 割合空間（0.0〜1.0）で比較するときの許容誤差。
	 * @note float の丸め誤差（[0,1] の差分で最大約 1.2e-7）を吸収する 0.0001pp 相当。
	 *       例: 0.50 と 0.47 の差は float では 0.0299999993 になり、素の比較では「3pp 未満」と誤る。
	 */
	constexpr double PercentEpsilon = 1.e-6;

	/** @brief 時刻[秒]の比較許容誤差（double の減算の丸め誤差を吸収する。0.3 と 2.3 の差は 2.0 未満になる） */
	constexpr double TimeEpsilon = 1.e-9;

	/** @brief 目盛り下端とみなす閾値（橋渡しの端点スナップで下端付近は厳密に 0.0 になる） */
	constexpr float ScaleBottomEpsilon = 1.e-4f;

	/** @brief 画面デバッグの行キー（WiredDevice の 40/41、橋渡しの 30/31 とは別枠） */
	constexpr uint64 HandRangeDebugKey = 42;

	/** @brief Value が Threshold 以上とみなせるか（Threshold ± Epsilon を同値扱い = 「ちょうど一致」は成立） */
	bool IsAtLeast(double Value, double Threshold, double Epsilon)
	{
		return Value + Epsilon >= Threshold;
	}

	/** @brief Value が Threshold を厳密に超えるか（Threshold ± Epsilon を同値扱い = 「ちょうど一致」は超過しない） */
	bool Exceeds(double Value, double Threshold, double Epsilon)
	{
		return Value - Epsilon > Threshold;
	}

	/** @brief 0.0〜1.0 の比率設定を実効値へ丸める（非有限値は既定値へ戻す） */
	double ResolveRatio(float InValue, double InDefault)
	{
		return FMath::IsFinite(InValue) ? FMath::Clamp(static_cast<double>(InValue), 0.0, 1.0) : InDefault;
	}

	/** @brief 秒設定を実効値へ丸める（最小値未満・非有限値は既定値へ戻す） */
	double ResolveSeconds(float InValue, double InDefault, double InMin)
	{
		return FMath::IsFinite(InValue) && InValue >= InMin ? static_cast<double>(InValue) : InDefault;
	}

	/** @brief 保持窓の相加平均を倍精度で返す（標本数 0 は呼び出し側で起こらない） */
	double WindowMean(double InSum, int32 InCount)
	{
		return InSum / static_cast<double>(FMath::Max(InCount, 1));
	}
}

UHandRangeMeasurementComponent::UHandRangeMeasurementComponent()
{
	// 橋渡し → センサの後ろで毎フレーム標本化する
	PrimaryComponentTick.bCanEverTick = true;
}

void UHandRangeMeasurementComponent::BeginPlay()
{
	Super::BeginPlay();

	// 参照が未設定なら同じ所有者のセンサ／橋渡しから自動で結ぶ。所有者に無い場合
	//（観察 Actor が正式 Pawn のコンポーネントを後から結び付ける構成）はここでは何もしない。
	// 結び付くまで Tick は何もしないため、警告も出さない
	ResolveDependencies();
}

void UHandRangeMeasurementComponent::TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// センサ／橋渡しが結び付くまで（外部からの結び付け待ちの間）は標本化しない
	if (!HandDetectorRef || !ArmBridgeRef)
	{
		return;
	}

	// --- 橋渡し → センサの後ろ（ResolveDependencies で保証）で、同一フレームの値と時刻を揃って読む ---
	FHandRangeSampleCore Sample;
	Sample.NowSec = FPlatformTime::Seconds();
	Sample.bValid = ReadSensorSample(Sample);
	ProcessSample(Sample);

	if (bShowDebug && GEngine)
	{
		const FHandRangeSnapshot Snapshot = GetSnapshot();
		GEngine->AddOnScreenDebugMessage(HandRangeDebugKey, 0.0f, FColor::Cyan, FString::Printf(
			TEXT("[HandRange] Phase=%d Hand=%.1f%% | Low=%.1f%% | Win=%d (target %.1f%%, rem %.2fs) | Range=%.1fpp"),
			static_cast<int32>(Snapshot.Phase), Snapshot.CurrentPercent * 100.0f,
			Snapshot.LowMeanPercent * 100.0f,
			Snapshot.HoldSampleCount, Snapshot.HoldTargetPercent * 100.0f, Snapshot.HoldRemainingSeconds,
			Snapshot.Result.RangePercentPoints));
	}
}

bool UHandRangeMeasurementComponent::ResolveDependencies()
{
	AActor* Owner = GetOwner();
	if (Owner)
	{
		if (!HandDetectorRef)
		{
			HandDetectorRef = Owner->FindComponentByClass<UHandHeightDetectorComponent>();
		}
		if (!ArmBridgeRef)
		{
			ArmBridgeRef = Owner->FindComponentByClass<UArmTrackerBridgeComponent>();
		}
	}

	// --- Tick 順序: 橋渡し → センサ → 本コンポーネント ---
	// 本コンポーネントは「注入直後のセンサ値」と「注入時刻」を同一フレームで揃って読む必要があるため、
	// センサを橋渡しの後ろ、自身を両者の後ろへ置く
	if (HandDetectorRef && ArmBridgeRef)
	{
		HandDetectorRef->AddTickPrerequisiteComponent(ArmBridgeRef);
	}
	if (ArmBridgeRef)
	{
		AddTickPrerequisiteComponent(ArmBridgeRef);
	}
	if (HandDetectorRef)
	{
		AddTickPrerequisiteComponent(HandDetectorRef);
	}
	return HandDetectorRef && ArmBridgeRef;
}

bool UHandRangeMeasurementComponent::BindExternalDependencies(UHandHeightDetectorComponent* InDetector, UArmTrackerBridgeComponent* InBridge)
{
	HandDetectorRef = InDetector;
	ArmBridgeRef = InBridge;
	if (!ResolveDependencies())
	{
		// 片方でも欠けていたら結び付けを外して待機へ戻す（次の呼び出しで再試行できる）
		HandDetectorRef = nullptr;
		ArmBridgeRef = nullptr;
		return false;
	}

	// 結び付いたフレームから標本化を始める。開始時に未完了分が残っていなければここでは何も起きない
	ResetProgress();
	return true;
}

bool UHandRangeMeasurementComponent::ReadSensorSample(FHandRangeSampleCore& OutSample) const
{
	const UHandHeightDetectorComponent* Detector = HandDetectorRef;
	const UArmTrackerBridgeComponent* Bridge = ArmBridgeRef;
	if (!Detector || !Bridge)
	{
		return false;
	}

	// --- 優先: 外設パス（橋渡しが注入に成功した真のソース時刻を使う） ---
	if (Detector->IsUsingExternalData())
	{
		// 橋渡しが「注入に成功した」と提示した時刻だけを採る（無効なら新サンプル無し）
		double TimestampSec = 0.0;
		if (!Bridge->GetLastInjectedSourceTimestampSec(TimestampSec))
		{
			return false;
		}
		OutSample.Percent = Detector->HandHeightPercent;
		OutSample.SourceTimestampSec = TimestampSec;
		OutSample.Source = EHandRangeSampleSource::Peripheral;
		return true;
	}

	// --- 代替: HandRef 実測パス（橋渡しが注入していない間のセンサ既定経路） ---
	// CameraRef/HandRef が有効で、このフレームの Tick が実測を計算済みのときだけ受け入れる
	//（旧キャッシュを再利用しない）。静止中も毎フレーム 1 標本となり、時刻は本フレームの
	// 処理時刻をソース時刻として流用する（実機の有線入力が無いときは手の実測値で測れる）
	if (Detector->CameraRef.IsValid() && Detector->HandRef.IsValid())
	{
		float HandZCm = 0.0f;
		if (Detector->GetEffectiveHandZCm(HandZCm))
		{
			OutSample.Percent = Detector->HandHeightPercent;
			OutSample.SourceTimestampSec = OutSample.NowSec;
			OutSample.Source = EHandRangeSampleSource::Desktop;
			return true;
		}
	}
	return false;
}

void UHandRangeMeasurementComponent::ProcessSample(const FHandRangeSampleCore& InSample)
{
	// --- 設定を実効値へ解決（実行中の変更を即反映し、異常値は既定値へ戻す） ---
	StallThreshold = ResolveSeconds(StallThresholdSeconds, 0.25, 0.01);
	DirectionGate = ResolveRatio(DirectionThreshold, 0.03);
	Tolerance = ResolveRatio(WindowTolerance, 0.02);
	HoldDuration = ResolveSeconds(HoldSeconds, 2.0, 0.0);

	// --- 1. 有効性と鮮度の関門 ---
	// 値が非有限、または処理時刻から見て直近標本が閾値より古ければ「信号なし」と同じ扱いにする
	const bool bFresh = InSample.bValid
		&& FMath::IsFinite(InSample.NowSec)
		&& FMath::IsFinite(InSample.Percent)
		&& FMath::IsFinite(InSample.SourceTimestampSec)
		&& !Exceeds(InSample.NowSec - InSample.SourceTimestampSec, StallThreshold, TimeEpsilon);
	bLastSampleValid = bFresh;
	if (!bFresh)
	{
		ClearRound(TEXT("信号なし／無効サンプル"));
		return;
	}
	CurrentPercent = InSample.Percent;

	// --- 1.5. 取得元の切替 ---
	// 外設（真のソース時刻）とデスクトップ（HandRef 実測）を跨いで上下限を継がせないため、
	// 切替のたびに未完了ラウンドを破棄する（完了済みの結果は保持）。信号の欠落を挟んだ
	// 切替は欠落側の破棄が先に走るため、ここでは両側に標本がある場合だけ扱う
	if (InSample.Source != EHandRangeSampleSource::None
		&& LastSource != EHandRangeSampleSource::None
		&& InSample.Source != LastSource)
	{
		ClearRound(TEXT("標本取得元の切替"));
	}
	LastSource = InSample.Source;

	// --- 2. 並び替え ---
	// 完了後は結果を保持するため、以後の標本では何も更新しない
	if (Phase == EHandRangePhase::Completed)
	{
		return;
	}

	if (bHasLastSample)
	{
		const double Gap = InSample.SourceTimestampSec - LastSampleTimestampSec;
		if (Gap == 0.0)
		{
			// 重複: 同一ソースサンプルに対する毎フレームの平滑値。推進にも平均にも入れない
			return;
		}
		if (Gap < 0.0)
		{
			// 時刻倒退: 未完了ラウンドを破棄し、当該標本からやり直す
			ClearRound(TEXT("サンプル時刻の倒退"));
		}
		else if (Exceeds(Gap, StallThreshold, TimeEpsilon))
		{
			// 断流: 未完了ラウンドを破棄し、当該標本からやり直す
			ClearRound(TEXT("サンプル間の断流"));
		}
	}
	LastSampleTimestampSec = InSample.SourceTimestampSec;
	bHasLastSample = true;

	// --- 3. ラウンド開始 ---
	if (Phase == EHandRangePhase::Idle)
	{
		BeginRound(InSample.Percent);
		return;
	}

	// --- 4. フェーズ別処理 ---
	ProcessOrderedSample(InSample);
}

FHandRangeSnapshot UHandRangeMeasurementComponent::GetSnapshot() const
{
	FHandRangeSnapshot Snapshot;
	Snapshot.Phase = Phase;
	Snapshot.bSampleValid = bLastSampleValid;
	Snapshot.CurrentPercent = CurrentPercent;
	Snapshot.HighWaterMarkPercent = HighWaterMark;
	Snapshot.LowMeanPercent = bHasLowMean ? LowMean : 0.0f;
	Snapshot.HoldSampleCount = WindowCount;
	Snapshot.Result = Result;

	if (IsHolding())
	{
		Snapshot.HoldTargetPercent = WindowFirstPercent;
		// 残り時間は完了判定と同じ時計（受け入れ済み標本のソース時刻）で出す。
		// 処理時刻で出すと表示だけ 0 に先走り、標本到着時に戻ることになるため使わない
		Snapshot.HoldRemainingSeconds = static_cast<float>(FMath::Clamp(
			HoldDuration - (LastSampleTimestampSec - WindowStartTimestampSec), 0.0, HoldDuration));
	}
	else if (Phase == EHandRangePhase::TrackingLow)
	{
		// これ以上下がれない位置で低点探索が止まっているときは「少し上げてから下ろす」へ誘導する
		Snapshot.bAtScaleBottom = CurrentPercent <= ScaleBottomEpsilon;
	}
	return Snapshot;
}

void UHandRangeMeasurementComponent::ResetMeasurement()
{
	ResetProgress();
	Result = FHandRangeResult();
	bLastSampleValid = false;
	CurrentPercent = 0.0f;
}

void UHandRangeMeasurementComponent::ClearRound(const TCHAR* InReason)
{
	// 破棄対象が無いときはログを出さない（信号待ちの毎フレームで埋まらないように）。
	// 完了済みラウンドは結果ごと保持する（信号が途切れてもリセットまで結果を出し続ける）
	if (Phase == EHandRangePhase::Idle || Phase == EHandRangePhase::Completed)
	{
		return;
	}

	UE_LOG(LogFishing, Log, TEXT("[HandRange] 未完了ラウンドを破棄（%s）: 直前フェーズ=%d 低点確定=%s"),
		InReason, static_cast<int32>(Phase), bHasLowMean ? TEXT("あり") : TEXT("なし"));
	ResetProgress();
}

void UHandRangeMeasurementComponent::ResetProgress()
{
	Phase = EHandRangePhase::Idle;
	HighWaterMark = 0.0f;
	LowMean = 0.0f;
	bHasLowMean = false;
	LastSampleTimestampSec = 0.0;
	bHasLastSample = false;
	ResetWindow();
}

void UHandRangeMeasurementComponent::BeginRound(float InPercent)
{
	Phase = EHandRangePhase::TrackingLow;
	// 第 1 標本を高水位の起点にする（ここから方向閾値分の下降が起こるまで標本化しない）
	HighWaterMark = InPercent;
}

void UHandRangeMeasurementComponent::ResetWindow()
{
	WindowStartTimestampSec = 0.0;
	WindowFirstPercent = 0.0f;
	WindowMin = 0.0f;
	WindowMax = 0.0f;
	WindowSum = 0.0;
	WindowCount = 0;
}

void UHandRangeMeasurementComponent::StartWindow(double InSourceTimestampSec, float InPercent)
{
	// 当該標本だけの窓を作る（破線の目標と保持時間の起点がこの標本へ揃う）
	WindowStartTimestampSec = InSourceTimestampSec;
	WindowFirstPercent = InPercent;
	WindowMin = InPercent;
	WindowMax = InPercent;
	WindowSum = static_cast<double>(InPercent);
	WindowCount = 1;
}

bool UHandRangeMeasurementComponent::AddToWindow(const FHandRangeSampleCore& InSample)
{
	// 候補の極差を倍精度で評価する（float 同士の減算の丸めで「ちょうど許容」が超過に化けるのを防ぐ）
	const float NewMin = FMath::Min(WindowMin, InSample.Percent);
	const float NewMax = FMath::Max(WindowMax, InSample.Percent);
	if (Exceeds(static_cast<double>(NewMax) - static_cast<double>(NewMin), Tolerance, PercentEpsilon))
	{
		StartWindow(InSample.SourceTimestampSec, InSample.Percent);
		return true;
	}

	WindowMin = NewMin;
	WindowMax = NewMax;
	WindowSum += static_cast<double>(InSample.Percent);
	++WindowCount;
	return false;
}

bool UHandRangeMeasurementComponent::PassesLowDirectionGate(float InPercent) const
{
	// 高水位は呼び出し側で先に更新してあること。比較は倍精度で行い、ちょうど閾値分の下降を成立させる
	return IsAtLeast(static_cast<double>(HighWaterMark) - static_cast<double>(InPercent), DirectionGate, PercentEpsilon);
}

bool UHandRangeMeasurementComponent::PassesHighDirectionGate(float InPercent) const
{
	return IsAtLeast(static_cast<double>(InPercent) - static_cast<double>(LowMean), DirectionGate, PercentEpsilon);
}

bool UHandRangeMeasurementComponent::IsHoldElapsed(double InSourceTimestampSec) const
{
	// 安定時間はソース時刻の差で測る（処理時刻の遅延やフレーム落ちに左右されない）
	return IsAtLeast(InSourceTimestampSec - WindowStartTimestampSec, HoldDuration, TimeEpsilon);
}

bool UHandRangeMeasurementComponent::IsHolding() const
{
	return Phase == EHandRangePhase::HoldingLow || Phase == EHandRangePhase::HoldingHigh;
}

void UHandRangeMeasurementComponent::ProcessOrderedSample(const FHandRangeSampleCore& InSample)
{
	switch (Phase)
	{
	case EHandRangePhase::TrackingLow:
		// 高水位（ラウンド内の最大標本）を更新してから方向閾値を判定する
		HighWaterMark = FMath::Max(HighWaterMark, InSample.Percent);
		if (PassesLowDirectionGate(InSample.Percent))
		{
			StartWindow(InSample.SourceTimestampSec, InSample.Percent);
			Phase = EHandRangePhase::HoldingLow;
		}
		break;

	case EHandRangePhase::HoldingLow:
		HighWaterMark = FMath::Max(HighWaterMark, InSample.Percent);
		if (!PassesLowDirectionGate(InSample.Percent))
		{
			// 高水位の近くへ戻った: 保持を放棄して低点探索へ戻る（当該標本では保持を開かない）
			ResetWindow();
			Phase = EHandRangePhase::TrackingLow;
			break;
		}
		AddToWindow(InSample);
		if (IsHoldElapsed(InSample.SourceTimestampSec))
		{
			CompleteLowHold();
		}
		break;

	case EHandRangePhase::TrackingHigh:
		if (PassesHighDirectionGate(InSample.Percent))
		{
			StartWindow(InSample.SourceTimestampSec, InSample.Percent);
			Phase = EHandRangePhase::HoldingHigh;
		}
		break;

	case EHandRangePhase::HoldingHigh:
		if (!PassesHighDirectionGate(InSample.Percent))
		{
			// 確定低点の近くへ戻った: 保持を放棄して高点探索へ戻る
			ResetWindow();
			Phase = EHandRangePhase::TrackingHigh;
			break;
		}
		AddToWindow(InSample);
		if (IsHoldElapsed(InSample.SourceTimestampSec))
		{
			CompleteHighHold();
		}
		break;

	default:
		break;
	}
}

void UHandRangeMeasurementComponent::CompleteLowHold()
{
	LowMean = static_cast<float>(WindowMean(WindowSum, WindowCount));
	bHasLowMean = true;
	UE_LOG(LogFishing, Log, TEXT("[HandRange] 低点を確定: %.1f%%（標本 %d 件）"), LowMean * 100.0f, WindowCount);

	ResetWindow();
	Phase = EHandRangePhase::TrackingHigh;
}

void UHandRangeMeasurementComponent::CompleteHighHold()
{
	const float HighMean = static_cast<float>(WindowMean(WindowSum, WindowCount));
	const int32 HighSampleCount = WindowCount;

	// 結果は 0〜100（パーセント / パーセントポイント）で確定する。範囲は高点 − 低点
	Result.bValid = true;
	Result.LowPercentPoints = static_cast<float>(static_cast<double>(LowMean) * 100.0);
	Result.HighPercentPoints = static_cast<float>(static_cast<double>(HighMean) * 100.0);
	// 高点保持窓の標本はすべて方向閾値を満たしているため範囲は必ず正になるが、表示の絶対値化として 0 で挟む
	const double RangePoints = (static_cast<double>(HighMean) - static_cast<double>(LowMean)) * 100.0;
	Result.RangePercentPoints = static_cast<float>(FMath::Max(0.0, RangePoints));

	UE_LOG(LogFishing, Log, TEXT("[HandRange] 測定完了: 低=%.1f%% 高=%.1f%% 範囲=%.1fpp（高点の標本 %d 件）"),
		Result.LowPercentPoints, Result.HighPercentPoints, Result.RangePercentPoints, HighSampleCount);

	ResetWindow();
	Phase = EHandRangePhase::Completed;

	OnHandRangeCompleted.Broadcast(Result);
}
