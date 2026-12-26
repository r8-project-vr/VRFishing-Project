// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

// ============================================================================
// BLE 自転車アダプタ（FFishingBleBicycle）の自動テスト。
//
// 対象:
//   - D4BD 1 バイト検証、単調時刻、既存デコーダ再利用、代次、有界イベントキュー
//   - 2026-12-24 実測の初読 00 と首四通知 01→03→02→00 の回放
//   - 合成入力による逆方向・再接続・静止停止・不正パケット
//
// 実行タイミング:
//   - フィルタは EditorContext + EngineFilter（手動/コマンド起動専用）。
//     SmokeFilter は付けない（BicycleDrive と同じ理由）。
//   - 起動方法: エディタ完全起動後に「Automation RunTests VRFishing.BleBicycle」
//
// 対象外:
//   - BLE 接続・購読・初読と通知の競合（主控のセッション側）
//   - 方向反転と 1 回転あたり周期数（Bridge / Settings の既存口径）
//   - 実機踩踏・PIE・Quest
// ============================================================================

#include "Lee/device/FishingBleBicycle.h"
#include "Misc/AutomationTest.h"
#include <limits>

namespace
{
	/** @brief 1 バイト状態を指定時刻で投入する */
	bool FeedState(FFishingBleBicycle& Adapter, uint8 State, double TimeSec)
	{
		TArray<uint8> Data;
		Data.Add(State);
		return Adapter.Feed(Data, TimeSec);
	}

	/** @brief 状態列を一定間隔で投入する（合成時刻） */
	void FeedSeq(FFishingBleBicycle& Adapter, double T0, double Dt, const uint8* States, int32 Count)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FeedState(Adapter, States[Index], T0 + Dt * static_cast<double>(Index));
		}
	}
}

// ---------------------------------------------------------------------------
// 1. 実測首段: 初読 00 + 通知 01→03→02→00 は物理正方向の 1 周期（測定中）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleMeasuredFirstCycle,
	"VRFishing.BleBicycle.MeasuredFirstCycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleMeasuredFirstCycle::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(7);

	// 2026-12-24 実測: D4BD 初読 00、首四通知 01, 03, 02, 00。時刻は合成。
	const uint8 Measured[] = { 0x00, 0x01, 0x03, 0x02, 0x00 };
	FeedSeq(Adapter, 10.0, 0.25, Measured, 5);

	const FBicycleDrainResult Drain = Adapter.Drain(11.0);
	TestEqual(TEXT("代次"), Drain.Generation, 7u);
	TestTrue(TEXT("快照有効"), Drain.Snapshot.bValid);
	TestEqual(TEXT("快照は最後の受信時刻を保持"), Drain.Snapshot.TimestampSec, 11.0);
	TestEqual(TEXT("正方向 1 周期"), Drain.Snapshot.ForwardCycles, static_cast<int64>(1));
	TestEqual(TEXT("逆方向 0 周期"), Drain.Snapshot.ReverseCycles, static_cast<int64>(0));
	TestEqual(TEXT("净辺 +4"), Drain.Snapshot.NetEdges, static_cast<int64>(4));
	TestEqual(TEXT("状態計数 5"), Drain.Snapshot.StateFrameCount, 5u);
	TestEqual(TEXT("完走イベント 1"), Drain.Events.Num(), 1);
	if (Drain.Events.Num() == 1)
	{
		TestEqual(TEXT("イベント方向は物理正"), Drain.Events[0].Dir, 1);
		TestEqual(TEXT("イベント代次"), Drain.Events[0].Generation, 7u);
		TestTrue(TEXT("初回周期は測定中"), Drain.Events[0].IsMeasuring());
		TestEqual(TEXT("イベント時刻は完了時刻"), Drain.Events[0].DeviceTimeSec, 11.0);
	}
	TestEqual(TEXT("首段の RPM は 0"), Drain.Snapshot.Rpm, 0.0);
	TestEqual(TEXT("首段フェーズは測定中"),
		static_cast<int32>(Drain.Snapshot.Phase),
		static_cast<int32>(EBicycleMotionPhase::Measuring));
	return true;
}

// ---------------------------------------------------------------------------
// 2. 初読を捨てて首通知 01 を基準にすると 3 辺しかなく周期未完了
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleMissingInitialRead,
	"VRFishing.BleBicycle.MissingInitialRead",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleMissingInitialRead::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(1);

	const uint8 NotifyOnly[] = { 0x01, 0x03, 0x02, 0x00 };
	FeedSeq(Adapter, 1.0, 0.2, NotifyOnly, 4);

	const FBicycleDrainResult Drain = Adapter.Drain(2.0);
	TestEqual(TEXT("初読なし: 完走イベント 0"), Drain.Events.Num(), 0);
	TestEqual(TEXT("初読なし: 正周期 0"), Drain.Snapshot.ForwardCycles, static_cast<int64>(0));
	TestEqual(TEXT("初読なし: 净辺 +3"), Drain.Snapshot.NetEdges, static_cast<int64>(3));
	return true;
}

// ---------------------------------------------------------------------------
// 3. 不正パケットは拒否し、空値を数値 0 とみなさない
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleRejectInvalidPacket,
	"VRFishing.BleBicycle.RejectInvalidPacket",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleRejectInvalidPacket::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(1);

	TArray<uint8> Empty;
	TestFalse(TEXT("空配列は拒否"), Adapter.Feed(Empty, 1.0));

	TArray<uint8> TwoBytes;
	TwoBytes.Add(0x00);
	TwoBytes.Add(0x01);
	TestFalse(TEXT("2 バイトは拒否"), Adapter.Feed(TwoBytes, 1.1));

	TArray<uint8> OutOfRange;
	OutOfRange.Add(0x04);
	TestFalse(TEXT("値 4 は拒否"), Adapter.Feed(OutOfRange, 1.2));

	TestFalse(TEXT("NaN 時刻は拒否"), FeedState(Adapter, 0x00, std::numeric_limits<double>::quiet_NaN()));

	const FBicycleMotionSnapshotCore Snap = Adapter.Snapshot(2.0);
	TestFalse(TEXT("不正のみでは快照無効"), Snap.bValid);
	TestEqual(TEXT("不正計数 4"), Snap.OtherFrameCount, 4u);
	TestEqual(TEXT("状態計数 0"), Snap.StateFrameCount, 0u);
	return true;
}

// ---------------------------------------------------------------------------
// 4. 単調時刻: 同一時刻は許可、逆行は拒否して状態を汚さない
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleMonotonicTime,
	"VRFishing.BleBicycle.MonotonicTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleMonotonicTime::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(1);

	TestTrue(TEXT("初回 00"), FeedState(Adapter, 0x00, 5.0));
	TestTrue(TEXT("同一時刻の 01 は許可"), FeedState(Adapter, 0x01, 5.0));
	TestFalse(TEXT("過去時刻は拒否"), FeedState(Adapter, 0x03, 4.9));

	const FBicycleMotionSnapshotCore Snap = Adapter.Snapshot(5.5);
	TestEqual(TEXT("逆行後も基準は 01"), Adapter.Drain(5.5).Snapshot.NetEdges, static_cast<int64>(1));
	TestEqual(TEXT("受理は 2 件"), Snap.StateFrameCount, 2u);
	TestEqual(TEXT("逆行は不正 1 件"), Snap.OtherFrameCount, 1u);
	TestEqual(TEXT("快照時刻は最後の受理時刻"), Snap.TimestampSec, 5.0);
	return true;
}

// ---------------------------------------------------------------------------
// 5. 同一状態の再送は計数するが辺にしない
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleDuplicateState,
	"VRFishing.BleBicycle.DuplicateState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleDuplicateState::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(1);

	TestTrue(TEXT("初回 00"), FeedState(Adapter, 0x00, 1.0));
	TestTrue(TEXT("重複 00"), FeedState(Adapter, 0x00, 1.2));
	TestTrue(TEXT("重複 00 再"), FeedState(Adapter, 0x00, 1.4));

	const FBicycleDrainResult Drain = Adapter.Drain(1.5);
	TestEqual(TEXT("重複では辺なし"), Drain.Snapshot.NetEdges, static_cast<int64>(0));
	TestEqual(TEXT("重複でも状態計数は増える"), Drain.Snapshot.StateFrameCount, 3u);
	TestEqual(TEXT("完走イベントなし"), Drain.Events.Num(), 0);
	TestEqual(TEXT("快照時刻は最後の重複時刻"), Drain.Snapshot.TimestampSec, 1.4);
	return true;
}

// ---------------------------------------------------------------------------
// 6. 合成逆方向 0→2→3→1→0 は物理逆の 1 周期
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleSyntheticReverse,
	"VRFishing.BleBicycle.SyntheticReverse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleSyntheticReverse::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(3);

	// 合成入力（実測ではない）
	const uint8 Reverse[] = { 0x00, 0x02, 0x03, 0x01, 0x00 };
	FeedSeq(Adapter, 0.0, 0.5, Reverse, 5);

	const FBicycleDrainResult Drain = Adapter.Drain(2.0);
	TestEqual(TEXT("逆周期 1"), Drain.Snapshot.ReverseCycles, static_cast<int64>(1));
	TestEqual(TEXT("正周期 0"), Drain.Snapshot.ForwardCycles, static_cast<int64>(0));
	TestEqual(TEXT("净辺 -4"), Drain.Snapshot.NetEdges, static_cast<int64>(-4));
	TestEqual(TEXT("完走イベント 1"), Drain.Events.Num(), 1);
	if (Drain.Events.Num() == 1)
	{
		TestEqual(TEXT("イベント方向は物理逆"), Drain.Events[0].Dir, -1);
		TestEqual(TEXT("イベント代次"), Drain.Events[0].Generation, 3u);
	}
	return true;
}

// ---------------------------------------------------------------------------
// 7. Reset は半周期と未消費イベントを破棄し、新しい代次を付ける
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleResetClearsHalfCycle,
	"VRFishing.BleBicycle.ResetClearsHalfCycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleResetClearsHalfCycle::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(1);

	// 半周期まで進めてイベント未 Drain のまま再接続
	const uint8 Half[] = { 0x00, 0x01, 0x03 };
	FeedSeq(Adapter, 0.0, 0.2, Half, 3);
	TestEqual(TEXT("再接続前の半周期"), Adapter.Snapshot(0.5).NetEdges, static_cast<int64>(2));

	Adapter.Reset(2);
	const FBicycleMotionSnapshotCore AfterReset = Adapter.Snapshot(1.0);
	TestFalse(TEXT("Reset 後は未受信"), AfterReset.bValid);
	TestEqual(TEXT("Reset 後の代次"), AfterReset.Generation, 2u);
	TestEqual(TEXT("Reset 後の状態計数"), AfterReset.StateFrameCount, 0u);

	// 再接続後の初読を新基準にし、旧半周期と結合して周期を捏造しない
	const uint8 After[] = { 0x02, 0x00, 0x01, 0x03 };
	FeedSeq(Adapter, 2.0, 0.2, After, 4);
	const FBicycleDrainResult Drain = Adapter.Drain(3.0);
	TestEqual(TEXT("再接続後の完走イベント 0"), Drain.Events.Num(), 0);
	TestEqual(TEXT("再接続後の正周期 0"), Drain.Snapshot.ForwardCycles, static_cast<int64>(0));
	TestEqual(TEXT("再接続後の代次"), Drain.Generation, 2u);
	return true;
}

// ---------------------------------------------------------------------------
// 8. Drain はイベントを取り出したあとキューを空にする
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleDrainEmptiesQueue,
	"VRFishing.BleBicycle.DrainEmptiesQueue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleDrainEmptiesQueue::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(1);

	const uint8 Cycle[] = { 0x00, 0x01, 0x03, 0x02, 0x00 };
	FeedSeq(Adapter, 0.0, 0.25, Cycle, 5);

	const FBicycleDrainResult First = Adapter.Drain(1.0);
	TestEqual(TEXT("1 回目 Drain は 1 件"), First.Events.Num(), 1);

	const FBicycleDrainResult Second = Adapter.Drain(1.1);
	TestEqual(TEXT("2 回目 Drain は空"), Second.Events.Num(), 0);
	TestEqual(TEXT("累計周期は保持"), Second.Snapshot.ForwardCycles, static_cast<int64>(1));
	return true;
}

// ---------------------------------------------------------------------------
// 9. 静止停止: 快照時刻は最後の受信時刻のまま、NowSec で停止判定する
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleIdleStopKeepsSampleTime,
	"VRFishing.BleBicycle.IdleStopKeepsSampleTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleIdleStopKeepsSampleTime::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(1);

	const uint8 Cycle[] = { 0x00, 0x01, 0x03, 0x02, 0x00 };
	FeedSeq(Adapter, 0.0, 1.0, Cycle, 5); // 周期完了 t=4.0。初回周期なので停止基礎 3 秒

	const FBicycleMotionSnapshotCore Moving = Adapter.Snapshot(4.0);
	TestEqual(TEXT("完了直後は測定中"),
		static_cast<int32>(Moving.Phase),
		static_cast<int32>(EBicycleMotionPhase::Measuring));
	TestEqual(TEXT("完了直後の快照時刻"), Moving.TimestampSec, 4.0);

	const FBicycleMotionSnapshotCore Idle = Adapter.Snapshot(7.1);
	TestEqual(TEXT("静止後も快照時刻は最後の受信時刻"), Idle.TimestampSec, 4.0);
	TestEqual(TEXT("基礎 3 秒超過で停止"),
		static_cast<int32>(Idle.Phase),
		static_cast<int32>(EBicycleMotionPhase::Stopped));
	TestEqual(TEXT("停止時 RPM は 0"), Idle.Rpm, 0.0);
	TestTrue(TEXT("静止でも快照は有効のまま"), Idle.bValid);
	return true;
}

// ---------------------------------------------------------------------------
// 10. 合成 2 周期: 第 2 周期で速度が確定する
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleSecondCycleRpm,
	"VRFishing.BleBicycle.SecondCycleRpm",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleSecondCycleRpm::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(1);

	// 合成: 0.5 秒間隔 × 4 辺 = 周期 2.0 秒 → RPM 30。2 周期分。
	const uint8 TwoCycles[] = { 0x00, 0x01, 0x03, 0x02, 0x00, 0x01, 0x03, 0x02, 0x00 };
	FeedSeq(Adapter, 0.0, 0.5, TwoCycles, 9);

	const FBicycleDrainResult Drain = Adapter.Drain(4.2);
	TestEqual(TEXT("正周期 2"), Drain.Snapshot.ForwardCycles, static_cast<int64>(2));
	TestEqual(TEXT("完走イベント 2"), Drain.Events.Num(), 2);
	if (Drain.Events.Num() == 2)
	{
		TestTrue(TEXT("第 1 周期は測定中"), Drain.Events[0].IsMeasuring());
		TestFalse(TEXT("第 2 周期は速度確定"), Drain.Events[1].IsMeasuring());
		TestEqual(TEXT("第 2 周期の平均間隔"), Drain.Events[1].AvgIntervalSec, 2.0);
		TestEqual(TEXT("第 2 周期の実効 RPM"), Drain.Events[1].GetRpm(), 30.0);
	}
	TestEqual(TEXT("快照 RPM 30"), Drain.Snapshot.Rpm, 30.0);
	return true;
}

// ---------------------------------------------------------------------------
// 11. 有界キュー: 容量超過時は最古を破棄して計数する
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBleBicycleBoundedQueue,
	"VRFishing.BleBicycle.BoundedQueue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBleBicycleBoundedQueue::RunTest(const FString& Parameters)
{
	FFishingBleBicycle Adapter;
	Adapter.Reset(1);

	// 基準 0 のあと、正方向 1 周期を 257 回完了させて Drain しない
	FeedState(Adapter, 0x00, 0.0);
	const uint8 Step[] = { 0x01, 0x03, 0x02, 0x00 };
	double TimeSec = 0.1;
	for (int32 CycleIndex = 0; CycleIndex < FFishingBleBicycle::MaxCycleEventQueueSize + 1; ++CycleIndex)
	{
		for (int32 StepIndex = 0; StepIndex < 4; ++StepIndex)
		{
			FeedState(Adapter, Step[StepIndex], TimeSec);
			TimeSec += 0.01;
		}
	}

	TestEqual(TEXT("破棄 1 件"), Adapter.GetDroppedCycleEventCount(), 1);
	const FBicycleDrainResult Drain = Adapter.Drain(TimeSec);
	TestEqual(TEXT("キューは容量まで"), Drain.Events.Num(), FFishingBleBicycle::MaxCycleEventQueueSize);
	TestEqual(TEXT("累計周期は破棄前の完了数"),
		Drain.Snapshot.ForwardCycles,
		static_cast<int64>(FFishingBleBicycle::MaxCycleEventQueueSize + 1));
	if (Drain.Events.Num() > 0)
	{
		// 最古 1 件が落ちたので、残先頭は 2 周期目の完了時刻
		TestEqual(TEXT("残先頭は 2 周期目"), Drain.Events[0].DeviceTimeSec, 0.1 + 0.01 * 7.0);
	}
	return true;
}
