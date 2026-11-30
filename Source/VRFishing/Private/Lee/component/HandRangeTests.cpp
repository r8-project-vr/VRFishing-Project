// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

// ============================================================================
// 手部可動範囲測定（UHandRangeMeasurementComponent）の自動テスト。
//
// 対象:
//   - ProcessSample（測定ロジックの唯一の入口）を実際に走らせ、標本化の境界を固定する
//     （開始静止 / 反転で取得しない / 許容超過で窓を作り直す / 重複時刻は標本に取らない /
//       断流で確定低点を破棄 / 再測定 / 18%→76% = 58pp / 境界値の一覧）
//
// 実行タイミング:
//   - フィルタは EditorContext + EngineFilter（手動/コマンド起動専用）。
//     BicycleDrive の自動テストと同じ理由で SmokeFilter は付けない（エディタ起動フェーズでの
//     自動実行は未初期化の状態で UObject を生成するため）。
//   - 起動方法: エディタ完全起動後に「Automation RunTests VRFishing.HandRange」
//
// 対象外:
//   - Tick 経由の結線（センサ / 橋渡しからの読み取り、Tick 順序）と橋渡しの時刻公開は World が
//     必要なため、ここでは検証しない（PIE / 実機での確認対象）。
//   - 標本は全て ProcessSample へ直接投入する（テスト側に判定を模倣した別実装は置かない）。
// ============================================================================

#include "Lee/component/FishingStateHandUpDown.h"
#include "Lee/component/HandRangeMeasurementComponent.h"
#include "Misc/AutomationTest.h"
#include "UObject/UObjectGlobals.h"
#include <limits>

namespace
{
	/** @brief 既定設定（断流 0.25 秒 / 方向 3pp / 許容 2pp / 保持 2.0 秒）の測定コンポーネントを生成する（World 非依存） */
	UHandRangeMeasurementComponent* MakeMeasurement()
	{
		return NewObject<UHandRangeMeasurementComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	}

	/**
	 * @brief フェーズの一致を検証する。
	 * @note FAutomationTestBase には列挙型用の TestEqual が無いため、数値へ寄せて比較する。
	 */
	bool PhaseEquals(FAutomationTestBase& Test, const TCHAR* What, EHandRangePhase Actual, EHandRangePhase Expected)
	{
		return Test.TestEqual(What, static_cast<int32>(Actual), static_cast<int32>(Expected));
	}

	/** @brief 有効サンプル 1 件を投入する（処理時刻 = ソース時刻） */
	void Feed(UHandRangeMeasurementComponent& Measurement, double SourceTimestampSec, float Percent)
	{
		FHandRangeSampleCore Sample;
		Sample.bValid = true;
		Sample.Percent = Percent;
		Sample.SourceTimestampSec = SourceTimestampSec;
		Sample.NowSec = SourceTimestampSec;
		Measurement.ProcessSample(Sample);
	}

	/** @brief 同じソース時刻のまま処理時刻だけを進めた標本を投入する（平滑値だけが動く状況の再現） */
	void FeedSameTimestamp(UHandRangeMeasurementComponent& Measurement, double SourceTimestampSec, double NowSec, float Percent)
	{
		FHandRangeSampleCore Sample;
		Sample.bValid = true;
		Sample.Percent = Percent;
		Sample.SourceTimestampSec = SourceTimestampSec;
		Sample.NowSec = NowSec;
		Measurement.ProcessSample(Sample);
	}

	/** @brief 信号なし（センサ無効）を処理時刻 NowSec で投入する */
	void FeedNoSignal(UHandRangeMeasurementComponent& Measurement, double NowSec)
	{
		FHandRangeSampleCore Sample;
		Sample.bValid = false;
		Sample.NowSec = NowSec;
		Measurement.ProcessSample(Sample);
	}

	/** @brief 取得元を指定して有効サンプル 1 件を投入する（処理時刻 = ソース時刻） */
	void FeedFromSource(UHandRangeMeasurementComponent& Measurement, EHandRangeSampleSource Source, double SourceTimestampSec, float Percent)
	{
		FHandRangeSampleCore Sample;
		Sample.bValid = true;
		Sample.Percent = Percent;
		Sample.SourceTimestampSec = SourceTimestampSec;
		Sample.NowSec = SourceTimestampSec;
		Sample.Source = Source;
		Measurement.ProcessSample(Sample);
	}

	/**
	 * @brief 同じ値を StepSec 間隔で Count 件投入する。
	 * @param Source 標本の取得元（既定 None。SourceSwitch の用例では実在の取得元を渡す）
	 */
	void FeedConstant(UHandRangeMeasurementComponent& Measurement, double FirstTimestampSec, float Percent, int32 Count, double StepSec = 0.1, EHandRangeSampleSource Source = EHandRangeSampleSource::None)
	{
		double TimestampSec = FirstTimestampSec;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FeedFromSource(Measurement, Source, TimestampSec, Percent);
			TimestampSec += StepSec;
		}
	}

	/** @brief 0.76 → 0.72 と下げて低点を確定させ、高点探索へ進める（最後のソース時刻 ≈ 102.1） */
	void ReachLowRecorded(UHandRangeMeasurementComponent& Measurement)
	{
		Feed(Measurement, 100.0, 0.76f);
		Feed(Measurement, 100.1, 0.72f);
		FeedConstant(Measurement, 100.2, 0.72f, 20);
	}

	/** @brief 低点 18% / 高点 76% のラウンドを完了まで進める（最後のソース時刻 ≈ 104.2） */
	void ReachCompleted18to76(UHandRangeMeasurementComponent& Measurement)
	{
		Feed(Measurement, 100.0, 0.30f);
		Feed(Measurement, 100.1, 0.18f);
		FeedConstant(Measurement, 100.2, 0.18f, 20);
		Feed(Measurement, 102.2, 0.76f);
		FeedConstant(Measurement, 102.3, 0.76f, 20);
	}

	/** @brief pp 系（0〜100）の比較許容（float 換算の丸めを吸収する） */
	constexpr float PointsTolerance = 1.e-3f;
}

// ---------------------------------------------------------------------------
// 1. 開始静止: 最初の有効標本から高水位を追跡し、方向閾値分の下降が無い限り保持を開かない
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeInitialStillness,
	"VRFishing.HandRange.InitialStillness",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeInitialStillness::RunTest(const FString& Parameters)
{
	UHandRangeMeasurementComponent* Measurement = MakeMeasurement();

	// 初期状態は信号待ち
	FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("初期状態は信号待ち"), Snapshot.Phase, EHandRangePhase::Idle);
	TestFalse(TEXT("初期状態は標本無し"), Snapshot.bSampleValid);

	// 0.76 で 3 秒間静止
	FeedConstant(*Measurement, 100.0, 0.76f, 31);
	Snapshot = Measurement->GetSnapshot();
	TestTrue(TEXT("静止中は有効サンプル"), Snapshot.bSampleValid);
	PhaseEquals(*this, TEXT("静止していても低点保持へ進まない"), Snapshot.Phase, EHandRangePhase::TrackingLow);
	TestEqual(TEXT("高水位は開始位置"), Snapshot.HighWaterMarkPercent, 0.76f);
	TestEqual(TEXT("保持窓は空のまま"), Snapshot.HoldSampleCount, 0);
	TestEqual(TEXT("低点は未確定"), Snapshot.LowMeanPercent, 0.0f);
	TestFalse(TEXT("結果は未確定"), Snapshot.Result.bValid);

	// 1.5pp 程度の微小な下降（ノイズ相当）が 1 秒続いても保持を開かない
	FeedConstant(*Measurement, 103.1, 0.745f, 11);
	Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("微小下降では保持を開かない"), Snapshot.Phase, EHandRangePhase::TrackingLow);
	TestEqual(TEXT("微小下降でも窓は空"), Snapshot.HoldSampleCount, 0);

	// 目盛り下端で開始した場合: これ以上下がれないため保持は開かず、下端で止まっていることを示す
	UHandRangeMeasurementComponent* Bottom = MakeMeasurement();
	FeedConstant(*Bottom, 200.0, 0.0f, 31);
	const FHandRangeSnapshot BottomSnapshot = Bottom->GetSnapshot();
	PhaseEquals(*this, TEXT("下端で開始しても低点保持へ進まない"), BottomSnapshot.Phase, EHandRangePhase::TrackingLow);
	TestTrue(TEXT("下端で止まっていることを示す"), BottomSnapshot.bAtScaleBottom);

	// 少し上げて（5pp）から下ろすと方向閾値を満たして保持へ進む。誘導表示は探索中のみ
	Feed(*Bottom, 203.1, 0.05f);
	TestFalse(TEXT("上げたところで下端の誘導を外す"), Bottom->GetSnapshot().bAtScaleBottom);
	Feed(*Bottom, 203.2, 0.0f);
	Snapshot = Bottom->GetSnapshot();
	PhaseEquals(*this, TEXT("下げ戻すと低点保持へ"), Snapshot.Phase, EHandRangePhase::HoldingLow);
	TestEqual(TEXT("窓の先頭は下端"), Snapshot.HoldTargetPercent, 0.0f);
	return true;
}

// ---------------------------------------------------------------------------
// 2. 反転で取得しない: 保持中に方向閾値を満たさなくなったら保持を放棄して探索へ戻る
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeReversalNotCaptured,
	"VRFishing.HandRange.ReversalNotCaptured",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeReversalNotCaptured::RunTest(const FString& Parameters)
{
	// --- 低点側 ---
	UHandRangeMeasurementComponent* Measurement = MakeMeasurement();
	Feed(*Measurement, 100.0, 0.76f);
	Feed(*Measurement, 100.1, 0.72f);
	PhaseEquals(*this, TEXT("4pp の下降で低点保持へ"), Measurement->GetSnapshot().Phase, EHandRangePhase::HoldingLow);

	// 高水位から 2.5pp まで戻った（方向閾値の 3pp を満たさない）→ 保持を放棄
	Feed(*Measurement, 100.2, 0.735f);
	FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("戻ったら低点探索へ"), Snapshot.Phase, EHandRangePhase::TrackingLow);
	TestEqual(TEXT("放棄で窓は空"), Snapshot.HoldSampleCount, 0);
	TestEqual(TEXT("低点は未確定のまま"), Snapshot.LowMeanPercent, 0.0f);

	// その位置で 3 秒静止しても低点として取得しない
	FeedConstant(*Measurement, 100.3, 0.735f, 31);
	Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("戻った位置で静止しても取得しない"), Snapshot.Phase, EHandRangePhase::TrackingLow);
	TestFalse(TEXT("結果は未確定"), Snapshot.Result.bValid);

	// --- 高点側（確定低点からの上昇で同じ規則） ---
	UHandRangeMeasurementComponent* High = MakeMeasurement();
	ReachLowRecorded(*High);
	PhaseEquals(*this, TEXT("下準備: 低点確定で高点探索"), High->GetSnapshot().Phase, EHandRangePhase::TrackingHigh);
	TestEqual(TEXT("下準備: 低点は 72%"), High->GetSnapshot().LowMeanPercent, 0.72f);

	Feed(*High, 102.2, 0.755f);
	PhaseEquals(*this, TEXT("3.5pp の上昇で高点保持へ"), High->GetSnapshot().Phase, EHandRangePhase::HoldingHigh);

	// 確定低点から 2pp まで沈んだ → 保持を放棄
	Feed(*High, 102.3, 0.740f);
	Snapshot = High->GetSnapshot();
	PhaseEquals(*this, TEXT("沈んだら高点探索へ"), Snapshot.Phase, EHandRangePhase::TrackingHigh);
	TestEqual(TEXT("放棄で窓は空（高点側）"), Snapshot.HoldSampleCount, 0);

	FeedConstant(*High, 102.4, 0.740f, 31);
	PhaseEquals(*this, TEXT("沈んだ位置で静止しても完了しない"), High->GetSnapshot().Phase, EHandRangePhase::TrackingHigh);
	TestFalse(TEXT("結果は未確定（高点側）"), High->GetResult().bValid);
	return true;
}

// ---------------------------------------------------------------------------
// 3. 許容超過で窓を作り直す: 破線の目標と進捗が当該標本へ揃う
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeToleranceRestart,
	"VRFishing.HandRange.ToleranceRestart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeToleranceRestart::RunTest(const FString& Parameters)
{
	UHandRangeMeasurementComponent* Measurement = MakeMeasurement();

	Feed(*Measurement, 100.0, 0.76f);
	Feed(*Measurement, 100.1, 0.72f);
	Feed(*Measurement, 100.2, 0.71f);
	Feed(*Measurement, 100.3, 0.70f);
	FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
	TestEqual(TEXT("極差 2pp（ちょうど許容）は同じ窓"), Snapshot.HoldSampleCount, 3);
	TestEqual(TEXT("窓の先頭は最初の標本のまま"), Snapshot.HoldTargetPercent, 0.72f);

	// 0.70 のまま 1.9 秒まで進める（元の窓なら次の 0.1 秒後に完了する）
	FeedConstant(*Measurement, 100.4, 0.70f, 17);
	Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("1.9 秒では未完了"), Snapshot.Phase, EHandRangePhase::HoldingLow);
	TestTrue(TEXT("残り 0.1 秒"), FMath::IsNearlyEqual(Snapshot.HoldRemainingSeconds, 0.1f, 1.e-4f));

	// 0.69 到達で極差 3pp → この標本で窓を作り直す
	Feed(*Measurement, 102.05, 0.69f);
	Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("作り直しても低点保持のまま"), Snapshot.Phase, EHandRangePhase::HoldingLow);
	TestEqual(TEXT("窓の先頭は作り直した標本"), Snapshot.HoldTargetPercent, 0.69f);
	TestEqual(TEXT("窓は当該標本のみ"), Snapshot.HoldSampleCount, 1);
	TestTrue(TEXT("進捗も戻る（残り 2 秒）"), FMath::IsNearlyEqual(Snapshot.HoldRemainingSeconds, 2.0f, 1.e-4f));

	// 元の予定時刻（102.1）が来ても完了しない
	Feed(*Measurement, 102.1, 0.69f);
	PhaseEquals(*this, TEXT("元の予定時刻では完了しない"), Measurement->GetSnapshot().Phase, EHandRangePhase::HoldingLow);

	// 作り直した窓の起点（102.05）から 2.0 秒で完了
	FeedConstant(*Measurement, 102.2, 0.69f, 19);
	PhaseEquals(*this, TEXT("1.95 秒では未完了"), Measurement->GetSnapshot().Phase, EHandRangePhase::HoldingLow);
	Feed(*Measurement, 104.05, 0.69f);
	Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("2.0 秒で低点確定"), Snapshot.Phase, EHandRangePhase::TrackingHigh);
	TestEqual(TEXT("確定低点は作り直した窓の平均"), Snapshot.LowMeanPercent, 0.69f);
	return true;
}

// ---------------------------------------------------------------------------
// 4. 重複時刻は標本に取らない: 推進にも平均にも入れない（毎フレームの平滑値は表示にだけ出す）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeDuplicateTimestamp,
	"VRFishing.HandRange.DuplicateTimestamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeDuplicateTimestamp::RunTest(const FString& Parameters)
{
	// --- 推進しない ---
	UHandRangeMeasurementComponent* Measurement = MakeMeasurement();
	Feed(*Measurement, 100.0, 0.50f);
	Feed(*Measurement, 100.1, 0.47f);
	PhaseEquals(*this, TEXT("下準備: 低点保持へ"), Measurement->GetSnapshot().Phase, EHandRangePhase::HoldingLow);

	// 同じソース時刻のまま処理時刻だけ進める（0.25 秒までは鮮度のある標本）。値は許容内で動く
	for (int32 Index = 1; Index <= 50; ++Index)
	{
		FeedSameTimestamp(*Measurement, 100.1, 100.1 + 0.005 * Index, 0.489f);
	}
	FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
	TestEqual(TEXT("重複では窓に追加しない"), Snapshot.HoldSampleCount, 1);
	TestEqual(TEXT("重複では保持時間が進まない"), Snapshot.HoldRemainingSeconds, 2.0f);
	TestEqual(TEXT("表示値は毎フレーム更新される"), Snapshot.CurrentPercent, 0.489f);
	TestEqual(TEXT("破線の目標は最初の標本のまま"), Snapshot.HoldTargetPercent, 0.47f);

	// 処理時刻がちょうど 0.25 秒後: まだ破棄しない
	FeedSameTimestamp(*Measurement, 100.1, 100.35, 0.47f);
	PhaseEquals(*this, TEXT("処理時刻 0.25 秒は破棄しない"), Measurement->GetSnapshot().Phase, EHandRangePhase::HoldingLow);

	// 0.26 秒後: 処理時刻から見て直近標本が古い → 未完了ラウンドを破棄
	FeedSameTimestamp(*Measurement, 100.1, 100.36, 0.47f);
	Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("処理時刻 0.26 秒で破棄"), Snapshot.Phase, EHandRangePhase::Idle);
	TestFalse(TEXT("古い標本は無効サンプル扱い"), Snapshot.bSampleValid);

	// --- 平均に入らない ---
	UHandRangeMeasurementComponent* Mean = MakeMeasurement();
	Feed(*Mean, 100.0, 0.50f);
	Feed(*Mean, 100.1, 0.47f);
	for (int32 Index = 1; Index <= 30; ++Index)
	{
		FeedSameTimestamp(*Mean, 100.1, 100.1 + 0.005 * Index, 0.489f);
	}
	// 100.3 〜 102.1 の 19 標本で窓の起点（100.1）から 2.0 秒に達する
	FeedConstant(*Mean, 100.3, 0.47f, 19);
	PhaseEquals(*this, TEXT("重複を挟んでも標本時刻で完了"), Mean->GetSnapshot().Phase, EHandRangePhase::TrackingHigh);
	// 重複（0.489 × 30 件）が標本に入っていれば平均は約 0.488 になる
	TestEqual(TEXT("確定低点は時刻の異なる標本のみの平均"), Mean->GetSnapshot().LowMeanPercent, 0.47f);
	return true;
}

// ---------------------------------------------------------------------------
// 5. 断流で確定低点を破棄: 標本間隔 / 処理時刻 / 信号なし の 3 経路
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeStallClearsLow,
	"VRFishing.HandRange.StallClearsLow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeStallClearsLow::RunTest(const FString& Parameters)
{
	// --- 5a. 標本間の断流 ---
	{
		UHandRangeMeasurementComponent* Measurement = MakeMeasurement();
		ReachLowRecorded(*Measurement);
		TestEqual(TEXT("下準備: 低点確定"), Measurement->GetSnapshot().LowMeanPercent, 0.72f);

		// 標本間隔がちょうど 0.25 秒: 破棄しない
		Feed(*Measurement, 102.35, 0.72f);
		FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
		PhaseEquals(*this, TEXT("間隔 0.25 秒は継続"), Snapshot.Phase, EHandRangePhase::TrackingHigh);
		TestEqual(TEXT("間隔 0.25 秒で低点は残る"), Snapshot.LowMeanPercent, 0.72f);

		// 標本間隔 0.26 秒: 未完了ラウンドを破棄し、当該標本から新しいラウンドを開始する
		Feed(*Measurement, 102.61, 0.72f);
		Snapshot = Measurement->GetSnapshot();
		PhaseEquals(*this, TEXT("間隔 0.26 秒で新しいラウンド（低点探索）"), Snapshot.Phase, EHandRangePhase::TrackingLow);
		TestEqual(TEXT("確定済みの低点は破棄"), Snapshot.LowMeanPercent, 0.0f);
		TestEqual(TEXT("新しいラウンドの高水位は当該標本"), Snapshot.HighWaterMarkPercent, 0.72f);
		TestFalse(TEXT("結果は未確定のまま"), Snapshot.Result.bValid);
	}

	// --- 5b. 処理時刻から見て直近標本が古い（新しい標本が来ないまま時間だけ経過） ---
	{
		UHandRangeMeasurementComponent* Measurement = MakeMeasurement();
		ReachLowRecorded(*Measurement);
		FeedSameTimestamp(*Measurement, 102.1, 102.36, 0.72f);
		FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
		PhaseEquals(*this, TEXT("標本が古くなったら信号待ちへ"), Snapshot.Phase, EHandRangePhase::Idle);
		TestEqual(TEXT("標本が古くなったら低点も破棄"), Snapshot.LowMeanPercent, 0.0f);

		// 破棄後も同じ古い標本が流れていても、ラウンドは開始しない
		FeedSameTimestamp(*Measurement, 102.1, 102.40, 0.72f);
		PhaseEquals(*this, TEXT("古い標本ではラウンドを開始しない"), Measurement->GetSnapshot().Phase, EHandRangePhase::Idle);

		// 新しい標本が来てからラウンドを開始する
		Feed(*Measurement, 102.5, 0.72f);
		PhaseEquals(*this, TEXT("新しい標本でラウンドを開始"), Measurement->GetSnapshot().Phase, EHandRangePhase::TrackingLow);
	}

	// --- 5c. 信号なし（センサの外部データモード解除） ---
	{
		UHandRangeMeasurementComponent* Measurement = MakeMeasurement();
		ReachLowRecorded(*Measurement);
		FeedNoSignal(*Measurement, 102.2);
		FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
		PhaseEquals(*this, TEXT("信号なしで信号待ちへ"), Snapshot.Phase, EHandRangePhase::Idle);
		TestFalse(TEXT("信号なしは無効サンプル"), Snapshot.bSampleValid);
		TestEqual(TEXT("信号なしで低点も破棄"), Snapshot.LowMeanPercent, 0.0f);
	}
	return true;
}

// ---------------------------------------------------------------------------
// 6. 再測定: 完了結果は保持され、リセットで消えて新しいラウンドで測り直せる
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeRemeasure,
	"VRFishing.HandRange.Remeasure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeRemeasure::RunTest(const FString& Parameters)
{
	UHandRangeMeasurementComponent* Measurement = MakeMeasurement();
	ReachCompleted18to76(*Measurement);
	TestTrue(TEXT("下準備: 完了"), Measurement->GetResult().bValid);

	// --- 完了後は標本が変わっても結果を保持する ---
	FeedConstant(*Measurement, 104.3, 0.30f, 11);
	FeedNoSignal(*Measurement, 110.0);
	FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("完了後はフェーズを保持"), Snapshot.Phase, EHandRangePhase::Completed);
	TestTrue(TEXT("完了後も結果を保持"), Snapshot.Result.bValid);
	TestEqual(TEXT("保持された範囲は 58pp"), Snapshot.Result.RangePercentPoints, 58.0f, PointsTolerance);

	// --- リセット: 結果と進行状態を消す ---
	Measurement->ResetMeasurement();
	Snapshot = Measurement->GetSnapshot();
	PhaseEquals(*this, TEXT("リセットで信号待ちへ"), Snapshot.Phase, EHandRangePhase::Idle);
	TestFalse(TEXT("リセットで結果を消す"), Snapshot.Result.bValid);
	TestFalse(TEXT("リセット直後は標本無し"), Snapshot.bSampleValid);
	TestEqual(TEXT("リセットで低点も消す"), Snapshot.LowMeanPercent, 0.0f);

	// --- 新しいラウンドで測り直す（50% → 80% = 30pp） ---
	Feed(*Measurement, 200.0, 0.60f);
	Feed(*Measurement, 200.1, 0.50f);
	FeedConstant(*Measurement, 200.2, 0.50f, 20);
	Feed(*Measurement, 202.2, 0.80f);
	FeedConstant(*Measurement, 202.3, 0.80f, 20);
	const FHandRangeResult Result = Measurement->GetResult();
	TestTrue(TEXT("再測定で完了"), Result.bValid);
	TestEqual(TEXT("再測定の低点"), Result.LowPercentPoints, 50.0f, PointsTolerance);
	TestEqual(TEXT("再測定の高点"), Result.HighPercentPoints, 80.0f, PointsTolerance);
	TestEqual(TEXT("再測定の範囲"), Result.RangePercentPoints, 30.0f, PointsTolerance);

	// --- 途中（低点確定済み・高点未測定）でのリセット: 確定済みの低点も消える ---
	UHandRangeMeasurementComponent* Midway = MakeMeasurement();
	ReachLowRecorded(*Midway);
	Midway->ResetMeasurement();
	TestEqual(TEXT("途中リセットで低点を消す"), Midway->GetSnapshot().LowMeanPercent, 0.0f);
	TestEqual(TEXT("途中リセットで窓も空"), Midway->GetSnapshot().HoldSampleCount, 0);
	return true;
}

// ---------------------------------------------------------------------------
// 7. 低点 18% → 高点 76% で範囲 58pp
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeRange18to76,
	"VRFishing.HandRange.Range18to76",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeRange18to76::RunTest(const FString& Parameters)
{
	UHandRangeMeasurementComponent* Measurement = MakeMeasurement();
	ReachCompleted18to76(*Measurement);

	const FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
	const FHandRangeResult Result = Measurement->GetResult();
	PhaseEquals(*this, TEXT("完了"), Snapshot.Phase, EHandRangePhase::Completed);
	TestTrue(TEXT("結果が有効"), Result.bValid);
	TestEqual(TEXT("低点は 18%"), Result.LowPercentPoints, 18.0f, PointsTolerance);
	TestEqual(TEXT("高点は 76%"), Result.HighPercentPoints, 76.0f, PointsTolerance);
	TestEqual(TEXT("範囲は 58pp"), Result.RangePercentPoints, 58.0f, PointsTolerance);
	TestTrue(TEXT("範囲は正の値"), Result.RangePercentPoints > 0.0f);

	// 高点保持の完了後は窓が空になり、保持表示は出ない
	TestEqual(TEXT("完了後は窓が空"), Snapshot.HoldSampleCount, 0);
	TestEqual(TEXT("完了後は残り時間 0"), Snapshot.HoldRemainingSeconds, 0.0f);
	return true;
}

// ---------------------------------------------------------------------------
// 8. 標本化の境界値（方向閾値 / 極差許容 / 保持時間 / 断流間隔 / 時刻倒退 / 無効値）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeSamplingBoundaries,
	"VRFishing.HandRange.SamplingBoundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeSamplingBoundaries::RunTest(const FString& Parameters)
{
	// --- 8a. 方向閾値: ちょうど 3pp は成立、2.99pp は不成立 ---
	//（0.50 − 0.47 は float では 0.0299999993 になるため、素の比較では 3pp と判定できない）
	{
		UHandRangeMeasurementComponent* Exact = MakeMeasurement();
		Feed(*Exact, 100.0, 0.50f);
		Feed(*Exact, 100.1, 0.470f);
		PhaseEquals(*this, TEXT("ちょうど 3pp の下降で保持へ"), Exact->GetSnapshot().Phase, EHandRangePhase::HoldingLow);

		UHandRangeMeasurementComponent* Short = MakeMeasurement();
		Feed(*Short, 100.0, 0.50f);
		Feed(*Short, 100.1, 0.471f);
		PhaseEquals(*this, TEXT("2.99pp の下降では保持を開かない"), Short->GetSnapshot().Phase, EHandRangePhase::TrackingLow);
	}

	// --- 8b. 極差許容: ちょうど 2pp は同じ窓、超えたら作り直す ---
	{
		UHandRangeMeasurementComponent* Within = MakeMeasurement();
		Feed(*Within, 100.0, 0.50f);
		Feed(*Within, 100.1, 0.47f);
		Feed(*Within, 100.2, 0.450f);
		FHandRangeSnapshot Snapshot = Within->GetSnapshot();
		TestEqual(TEXT("ちょうど 2pp は同じ窓"), Snapshot.HoldSampleCount, 2);
		TestEqual(TEXT("先頭標本は変わらない"), Snapshot.HoldTargetPercent, 0.47f);

		Feed(*Within, 100.3, 0.449f);
		Snapshot = Within->GetSnapshot();
		TestEqual(TEXT("2.1pp で窓を作り直す"), Snapshot.HoldSampleCount, 1);
		TestEqual(TEXT("作り直した窓の先頭"), Snapshot.HoldTargetPercent, 0.449f);
	}

	// --- 8c. 保持時間: ちょうど 2.0 秒で完了（0.3 と 2.3 の差は double で 2.0 未満になる） ---
	{
		UHandRangeMeasurementComponent* Hold = MakeMeasurement();
		Feed(*Hold, 0.1, 0.50f);
		Feed(*Hold, 0.3, 0.47f);
		FeedConstant(*Hold, 0.55, 0.47f, 7, 0.25);
		Feed(*Hold, 2.29, 0.47f);
		PhaseEquals(*this, TEXT("窓の起点から 1.99 秒では未完了"), Hold->GetSnapshot().Phase, EHandRangePhase::HoldingLow);
		TestTrue(TEXT("残りは 0.01 秒"), FMath::IsNearlyEqual(Hold->GetSnapshot().HoldRemainingSeconds, 0.01f, 1.e-5f));
		Feed(*Hold, 2.3, 0.47f);
		PhaseEquals(*this, TEXT("ちょうど 2.0 秒で低点確定"), Hold->GetSnapshot().Phase, EHandRangePhase::TrackingHigh);
	}

	// --- 8d. 断流間隔: ちょうど 0.25 秒は継続（0.3 と 0.55 の差は double で 0.25 を超える）、0.2501 秒で破棄 ---
	{
		UHandRangeMeasurementComponent* Exact = MakeMeasurement();
		Feed(*Exact, 0.3, 0.50f);
		Feed(*Exact, 0.55, 0.47f);
		PhaseEquals(*this, TEXT("間隔ちょうど 0.25 秒は継続して保持へ"), Exact->GetSnapshot().Phase, EHandRangePhase::HoldingLow);

		UHandRangeMeasurementComponent* Over = MakeMeasurement();
		Feed(*Over, 100.0, 0.50f);
		Feed(*Over, 100.2501, 0.47f);
		const FHandRangeSnapshot Snapshot = Over->GetSnapshot();
		PhaseEquals(*this, TEXT("間隔 0.2501 秒で破棄して低点探索からやり直す"), Snapshot.Phase, EHandRangePhase::TrackingLow);
		TestEqual(TEXT("やり直し後の高水位は当該標本"), Snapshot.HighWaterMarkPercent, 0.47f);
	}

	// --- 8e. 時刻倒退: 未完了ラウンドを破棄し、当該標本からやり直す ---
	{
		UHandRangeMeasurementComponent* Regress = MakeMeasurement();
		Feed(*Regress, 100.2, 0.50f);
		Feed(*Regress, 100.1, 0.47f);
		FHandRangeSnapshot Snapshot = Regress->GetSnapshot();
		PhaseEquals(*this, TEXT("時刻倒退で低点探索からやり直す"), Snapshot.Phase, EHandRangePhase::TrackingLow);
		TestEqual(TEXT("やり直し後の高水位は当該標本（倒退）"), Snapshot.HighWaterMarkPercent, 0.47f);

		// やり直し後は当該標本の時刻が基準になる
		Feed(*Regress, 100.2, 0.44f);
		PhaseEquals(*this, TEXT("倒退後は新しい基準で保持へ"), Regress->GetSnapshot().Phase, EHandRangePhase::HoldingLow);
	}

	// --- 8f. 無効値: 非有限の値・時刻は未完了ラウンドを破棄する ---
	{
		UHandRangeMeasurementComponent* Invalid = MakeMeasurement();
		Feed(*Invalid, 100.0, 0.50f);
		Feed(*Invalid, 100.1, 0.47f);

		FHandRangeSampleCore Sample;
		Sample.bValid = true;
		Sample.Percent = std::numeric_limits<float>::quiet_NaN();
		Sample.SourceTimestampSec = 100.2;
		Sample.NowSec = 100.2;
		Invalid->ProcessSample(Sample);
		PhaseEquals(*this, TEXT("非有限値で破棄"), Invalid->GetSnapshot().Phase, EHandRangePhase::Idle);
		TestFalse(TEXT("非有限値は無効サンプル"), Invalid->GetSnapshot().bSampleValid);

		Feed(*Invalid, 100.3, 0.50f);
		Sample.Percent = 0.47f;
		Sample.SourceTimestampSec = std::numeric_limits<double>::quiet_NaN();
		Sample.NowSec = 100.4;
		Invalid->ProcessSample(Sample);
		PhaseEquals(*this, TEXT("非有限の時刻で破棄"), Invalid->GetSnapshot().Phase, EHandRangePhase::Idle);
	}

	// --- 8g. 古い標本でラウンドを開始しない（処理時刻から 0.26 秒以上前の標本） ---
	{
		UHandRangeMeasurementComponent* Stale = MakeMeasurement();
		FeedSameTimestamp(*Stale, 100.0, 100.26, 0.50f);
		PhaseEquals(*this, TEXT("古い標本ではラウンドを開始しない"), Stale->GetSnapshot().Phase, EHandRangePhase::Idle);
		TestFalse(TEXT("古い標本は無効サンプル扱い"), Stale->GetSnapshot().bSampleValid);
	}
	return true;
}

// ---------------------------------------------------------------------------
// 9. 共有ガイド更新（全目盛り [0,1]）: 本編と同じ端 clamp・単程 1 回・待ち反転の境界
// ---------------------------------------------------------------------------
// ※ BP_XRPawn 実測値（速度 0.30・待ち幅比 0.20）で UpdateArrowGuide を直接走らせる
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeArrowGuideFullScale,
	"VRFishing.HandRange.ArrowGuideFullScale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeArrowGuideFullScale::RunTest(const FString& Parameters)
{
	// --- 9a. 下端から上端へ: ちょうど上端で clamp し単程 1 回を返す ---
	{
		float Position = 0.0f;
		EFishArrowState State = EFishArrowState::MovingUp;
		bool bReached = false;
		for (int32 Step = 0; Step < 40 && !bReached; ++Step)
		{
			bReached = UFishingStateHandUpDown::UpdateArrowGuide(Position, State, 0.0f, 1.0f, 0.3f, 0.2f, 0.5f, 0.1f);
		}
		TestTrue(TEXT("上端へ到達する"), bReached);
		TestEqual(TEXT("上端で clamp する"), Position, 1.0f);
		TestTrue(TEXT("上端で待機へ"), State == EFishArrowState::WaitingAtTop);
	}

	// --- 9b. 上端待ち: 判定帯（>= 0.8）の手値でだけ折り返す（範囲外の 1.0 もそのまま比較） ---
	{
		float Position = 1.0f;
		EFishArrowState State = EFishArrowState::WaitingAtTop;

		bool bReached = UFishingStateHandUpDown::UpdateArrowGuide(Position, State, 0.0f, 1.0f, 0.3f, 0.2f, 0.5f, 0.1f);
		TestFalse(TEXT("待機フレームは単程を返さない"), bReached);
		TestEqual(TEXT("待機中は上端のまま"), Position, 1.0f);

		UFishingStateHandUpDown::UpdateArrowGuide(Position, State, 0.0f, 1.0f, 0.3f, 0.2f, 0.79f, 0.1f);
		TestTrue(TEXT("手 0.79 では上端待ちのまま"), State == EFishArrowState::WaitingAtTop);

		UFishingStateHandUpDown::UpdateArrowGuide(Position, State, 0.0f, 1.0f, 0.3f, 0.2f, 0.80f, 0.1f);
		TestTrue(TEXT("手 0.80 で下降へ反転"), State == EFishArrowState::MovingDown);
	}

	// --- 9c. 上端から下端へ: 下端 clamp・単程 1 回・下端待ち（判定帯 <= 0.2） ---
	{
		float Position = 1.0f;
		EFishArrowState State = EFishArrowState::MovingDown;
		bool bReached = false;
		for (int32 Step = 0; Step < 40 && !bReached; ++Step)
		{
			bReached = UFishingStateHandUpDown::UpdateArrowGuide(Position, State, 0.0f, 1.0f, 0.3f, 0.2f, 0.5f, 0.1f);
		}
		TestTrue(TEXT("下端へ到達する"), bReached);
		TestEqual(TEXT("下端で clamp する"), Position, 0.0f);
		TestTrue(TEXT("下端で待機へ"), State == EFishArrowState::WaitingAtBottom);

		// 範囲外（1.0）の手値でも下判定帯外なら待ちを続ける。0.2 ちょうどで上昇へ反転する
		UFishingStateHandUpDown::UpdateArrowGuide(Position, State, 0.0f, 1.0f, 0.3f, 0.2f, 1.0f, 0.1f);
		TestTrue(TEXT("手 1.0（範囲外超）では下端待ちのまま"), State == EFishArrowState::WaitingAtBottom);
		UFishingStateHandUpDown::UpdateArrowGuide(Position, State, 0.0f, 1.0f, 0.3f, 0.2f, 0.2f, 0.1f);
		TestTrue(TEXT("手 0.2 ちょうどで上昇へ反転"), State == EFishArrowState::MovingUp);
	}
	return true;
}

// ---------------------------------------------------------------------------
// 10. 共有ガイド更新（測定範囲 [0.18, 0.76]）: 目標は測った上下限に clamp、待ち反転は範囲幅に比例
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeArrowGuideMeasuredRange,
	"VRFishing.HandRange.ArrowGuideMeasuredRange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeArrowGuideMeasuredRange::RunTest(const FString& Parameters)
{
	const float Low = 0.18f;
	const float High = 0.76f;
	// 端の判定幅は範囲幅に比例する（0.58 × 0.20 = 0.116。上端は手 >= 0.644、下端は手 <= 0.296 で反転）

	// --- 10a. 測定完了後と同じ初期化（上端・待ち）から下降反転まで ---
	{
		float Position = High;
		EFishArrowState State = EFishArrowState::WaitingAtTop;

		UFishingStateHandUpDown::UpdateArrowGuide(Position, State, Low, High, 0.3f, 0.2f, 0.60f, 0.1f);
		TestTrue(TEXT("手 0.60（判定帯外）では上端待ちのまま"), State == EFishArrowState::WaitingAtTop);
		TestEqual(TEXT("待機中は測った上端のまま"), Position, High);

		// 範囲外超（1.0）の手値でも上判定帯に入るので下降へ反転する
		UFishingStateHandUpDown::UpdateArrowGuide(Position, State, Low, High, 0.3f, 0.2f, 1.0f, 0.1f);
		TestTrue(TEXT("手 1.0 で下降へ反転"), State == EFishArrowState::MovingDown);
	}

	// --- 10b. 下降: 下端は測った low に一致して止まり、単程を返す ---
	{
		float Position = High;
		EFishArrowState State = EFishArrowState::MovingDown;
		bool bReached = false;
		for (int32 Step = 0; Step < 30 && !bReached; ++Step)
		{
			bReached = UFishingStateHandUpDown::UpdateArrowGuide(Position, State, Low, High, 0.3f, 0.2f, 0.5f, 0.1f);
		}
		TestTrue(TEXT("下端へ到達する"), bReached);
		TestEqual(TEXT("下端は測った low に一致"), Position, Low);
		TestTrue(TEXT("下端で待機へ"), State == EFishArrowState::WaitingAtBottom);
	}

	// --- 10c. 下端待ち: 判定帯外（0.30）では待ち、範囲外超（0.0）で上昇へ反転して上端へ戻る ---
	{
		float Position = Low;
		EFishArrowState State = EFishArrowState::WaitingAtBottom;

		UFishingStateHandUpDown::UpdateArrowGuide(Position, State, Low, High, 0.3f, 0.2f, 0.30f, 0.1f);
		TestTrue(TEXT("手 0.30 では下端待ちのまま"), State == EFishArrowState::WaitingAtBottom);

		UFishingStateHandUpDown::UpdateArrowGuide(Position, State, Low, High, 0.3f, 0.2f, 0.0f, 0.1f);
		TestTrue(TEXT("手 0.0 で上昇へ反転"), State == EFishArrowState::MovingUp);

		bool bReached = false;
		for (int32 Step = 0; Step < 30 && !bReached; ++Step)
		{
			bReached = UFishingStateHandUpDown::UpdateArrowGuide(Position, State, Low, High, 0.3f, 0.2f, 0.5f, 0.1f);
		}
		TestTrue(TEXT("上端へ戻る"), bReached);
		TestEqual(TEXT("上端は測った high に一致"), Position, High);
	}
	return true;
}

// ---------------------------------------------------------------------------
// 11. 取得元の切替: 外設⇔デスクトップで未完了ラウンドを破棄し、完了済みの結果は保持する
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHandRangeSourceSwitch,
	"VRFishing.HandRange.SourceSwitch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHandRangeSourceSwitch::RunTest(const FString& Parameters)
{
	// --- 11a. 低点確定後に外設→デスクトップへ切替: 未完了ラウンドを破棄して新しいラウンドへ ---
	{
		UHandRangeMeasurementComponent* Measurement = MakeMeasurement();
		FeedFromSource(*Measurement, EHandRangeSampleSource::Peripheral, 100.0, 0.50f);
		FeedFromSource(*Measurement, EHandRangeSampleSource::Peripheral, 100.1, 0.47f);
		FeedConstant(*Measurement, 100.2, 0.47f, 20, 0.1, EHandRangeSampleSource::Peripheral);
		FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
		PhaseEquals(*this, TEXT("下準備: 低点確定で高点探索"), Snapshot.Phase, EHandRangePhase::TrackingHigh);
		TestEqual(TEXT("下準備: 低点は 47%"), Snapshot.LowMeanPercent, 0.47f);

		// 切替後の最初の標本（デスクトップ。時刻は継続値）で未完了ラウンドを破棄する
		FeedFromSource(*Measurement, EHandRangeSampleSource::Desktop, 102.2, 0.47f);
		Snapshot = Measurement->GetSnapshot();
		PhaseEquals(*this, TEXT("切替で新しいラウンド（低点探索）"), Snapshot.Phase, EHandRangePhase::TrackingLow);
		TestEqual(TEXT("切替で確定 low 点を破棄"), Snapshot.LowMeanPercent, 0.0f);
		TestEqual(TEXT("切替後の高水位は当該標本"), Snapshot.HighWaterMarkPercent, 0.47f);
	}

	// --- 11b. 完了後にデスクトップ→外設へ切替: 結果は保持され、進行は完了のまま ---
	{
		UHandRangeMeasurementComponent* Measurement = MakeMeasurement();
		FeedFromSource(*Measurement, EHandRangeSampleSource::Desktop, 100.0, 0.30f);
		FeedFromSource(*Measurement, EHandRangeSampleSource::Desktop, 100.1, 0.18f);
		FeedConstant(*Measurement, 100.2, 0.18f, 20, 0.1, EHandRangeSampleSource::Desktop);
		FeedFromSource(*Measurement, EHandRangeSampleSource::Desktop, 102.2, 0.76f);
		FeedConstant(*Measurement, 102.3, 0.76f, 20, 0.1, EHandRangeSampleSource::Desktop);
		TestTrue(TEXT("下準備: 完了"), Measurement->GetResult().bValid);

		// 切替後の標本でも完了状態と結果を保つ（未完了ラウンドの破棄対象が無い）
		FeedFromSource(*Measurement, EHandRangeSampleSource::Peripheral, 104.3, 0.30f);
		const FHandRangeSnapshot Snapshot = Measurement->GetSnapshot();
		PhaseEquals(*this, TEXT("切替でも完了を保持"), Snapshot.Phase, EHandRangePhase::Completed);
		TestTrue(TEXT("切替でも結果を保持"), Snapshot.Result.bValid);
		TestEqual(TEXT("保持された範囲は 58pp"), Snapshot.Result.RangePercentPoints, 58.0f, PointsTolerance);
	}
	return true;
}
