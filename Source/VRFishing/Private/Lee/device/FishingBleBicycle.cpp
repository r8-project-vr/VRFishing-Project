// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/device/FishingBleBicycle.h"

void FFishingBleBicycle::Reset(uint32 Generation)
{
	Decoder.Reset();
	CycleEventQueue.Reset();
	ConnectionGeneration = Generation;
	bHasSample = false;
	LastSampleTimeSec = 0.0;
	StateFrameCount = 0;
	OtherFrameCount = 0;
	DroppedCycleEventCount = 0;
}

bool FFishingBleBicycle::Feed(const TArray<uint8>& Data, double TimeSec)
{
	// 防御: D4BD は 1 バイトかつ 0..3 のみ。空配列や複数バイトは数値 0 とみなさない
	if (Data.Num() != 1 || Data[0] > 3)
	{
		++OtherFrameCount;
		return false;
	}

	// 防御: 非有限時刻はデコーダ内部の間隔計算を壊すため受理しない
	if (!FMath::IsFinite(TimeSec))
	{
		++OtherFrameCount;
		return false;
	}

	// 単調時刻: 同一時刻の連続パケットは許可し、過去への逆行だけ拒否する
	if (bHasSample && TimeSec < LastSampleTimeSec)
	{
		++OtherFrameCount;
		return false;
	}

	Decoder.Feed(TimeSec, static_cast<std::int32_t>(Data[0]));
	HarvestCycleEvents();

	++StateFrameCount;
	LastSampleTimeSec = TimeSec;
	bHasSample = true;
	return true;
}

FBicycleMotionSnapshotCore FFishingBleBicycle::Snapshot(double NowSec) const
{
	FBicycleMotionSnapshotCore Core;
	Core.Generation = ConnectionGeneration;
	Core.StateFrameCount = StateFrameCount;
	Core.InfoFrameCount = 0;
	Core.OtherFrameCount = OtherFrameCount;

	if (!bHasSample)
	{
		return Core;
	}

	// 非有限の現在時刻では停止判定が壊れるため、最後の受信時刻で代替する
	const double QueryTimeSec = FMath::IsFinite(NowSec) ? NowSec : LastSampleTimeSec;
	const FBicycleMotionDecoderSnapshot Snap = Decoder.MakeSnapshot(QueryTimeSec);

	Core.bValid = true;
	// スナップショット時刻は問い合わせ時刻ではなく、最後に受理したパケットの受信時刻を保持する
	Core.TimestampSec = LastSampleTimeSec;
	Core.Rpm = Snap.Rpm;
	Core.PhysDir = Snap.PhysDir;
	Core.Phase = Snap.Phase;
	Core.ForwardCycles = Snap.ForwardCycles;
	Core.ReverseCycles = Snap.ReverseCycles;
	Core.NetEdges = Snap.NetEdges;
	Core.InvalidTransitions = Snap.InvalidTransitions;
	Core.SecondsSinceLastCycle = Snap.SecondsSinceLastCycle;
	return Core;
}

FBicycleDrainResult FFishingBleBicycle::Drain(double NowSec)
{
	FBicycleDrainResult Result;
	Result.Generation = ConnectionGeneration;
	Result.Snapshot = Snapshot(NowSec);
	Result.Events = MoveTemp(CycleEventQueue);
	CycleEventQueue.Reset();
	return Result;
}

void FFishingBleBicycle::HarvestCycleEvents()
{
	FBicycleCycleEvent RawEvents[16];
	const int32 NumEvents = Decoder.DrainCycleEvents(RawEvents, 16);
	for (int32 Index = 0; Index < NumEvents; ++Index)
	{
		FBicycleCycleEventCore CoreEvent;
		CoreEvent.DeviceTimeSec = RawEvents[Index].TimestampSec;
		CoreEvent.Dir = RawEvents[Index].Dir;
		CoreEvent.AvgIntervalSec = RawEvents[Index].AvgIntervalSec;
		CoreEvent.Generation = ConnectionGeneration;
		EnqueueCycleEvent(CoreEvent);
	}
}

void FFishingBleBicycle::EnqueueCycleEvent(const FBicycleCycleEventCore& Event)
{
	if (CycleEventQueue.Num() >= MaxCycleEventQueueSize)
	{
		CycleEventQueue.RemoveAt(0);
		++DroppedCycleEventCount;
	}
	CycleEventQueue.Add(Event);
}
