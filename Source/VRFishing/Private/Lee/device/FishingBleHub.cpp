#include "Lee/device/FishingBleHub.h"
#include "VRFishingLog.h"
#include "Misc/ConfigCacheIni.h"
#include "String/LexFromString.h"
#include "Misc/Paths.h"

#if !PLATFORM_WINDOWS
TUniquePtr<IFishingBleTransport> CreateFishingBleTransport()
{
	return nullptr;
}
#endif

const TCHAR* FFishingBleSlot::Stage() const
{
	if (!bEnabled) { return TEXT("Disabled"); }
	if (Binding.Id.IsEmpty()) { return TEXT("Unbound"); }
	if (Ready()) { return TEXT("Subscribed"); }
	if (bLinked) { return TEXT("Linked"); }
	if (Transport) { return TEXT("Connecting"); }
	return Error.IsEmpty() ? TEXT("Bound") : TEXT("Retry");
}

EFishingWiredDeviceState FFishingBleHub::State() const
{
	if (!Slot.bEnabled || Slot.Binding.Id.IsEmpty()) { return EFishingWiredDeviceState::Idle; }
	if (Slot.Ready()) { return EFishingWiredDeviceState::Connected; }
	return Slot.Transport ? EFishingWiredDeviceState::Connecting : EFishingWiredDeviceState::Disconnected;
}

FFishingBleHub::FFishingBleHub(uint32& InGeneration, bool bBikeEnabled,
	const FString& InPath, FFactory InFactory)
	: Generation(InGeneration), Path(InPath), Factory(MoveTemp(InFactory))
{
	Slot.bEnabled = bBikeEnabled;
	if (!Path.IsEmpty() && FPaths::FileExists(Path))
	{
		FConfigFile File;
		File.Read(Path);
		File.GetString(TEXT("Arm"), TEXT("Id"), ReservedDevice.Id);
		File.GetString(TEXT("Bike"), TEXT("Id"), Slot.Binding.Id);
		File.GetString(TEXT("Bike"), TEXT("Tail"), Slot.Binding.Tail);
		if (Slot.Binding.Matches(ReservedDevice))
		{
			Slot.Binding = {};
			UE_LOG(LogFishing, Warning, TEXT("[BLE] Duplicate binding ignored. Bind Bike again."));
		}
	}
	ResetWorld();
}

FFishingBleHub::~FFishingBleHub()
{
	if (Scanner) { Scanner->Stop(); }
	if (Slot.Transport) { Slot.Transport->Stop(); }
}

bool FFishingBleHub::Bind(const FFishingBleIdentity& Device)
{
	if (!Slot.bEnabled || Device.Matches(ReservedDevice)) { return false; }
	if (!Path.IsEmpty())
	{
		FConfigFile File;
		if (FPaths::FileExists(Path)) { File.Read(Path); }
		File.SetString(TEXT("Bike"), TEXT("Id"), *Device.Id);
		File.SetString(TEXT("Bike"), TEXT("Tail"), *Device.Tail);
		if (!File.Write(Path, false)) { return false; }
	}
	Slot.Binding = Device;
	ResetSlot();
	return true;
}

void FFishingBleHub::ResetWorld()
{
	if (Scanner) { Scanner->Stop(); Scanner.Reset(); }
	Devices.Reset();
	CaptureUntil = 0;
	ResetSlot();
}

void FFishingBleHub::ResetSlot()
{
	if (Slot.Transport) { Slot.Transport->Stop(); }
	FFishingBleSlot Fresh;
	Fresh.Binding = MoveTemp(Slot.Binding);
	Fresh.bEnabled = Slot.bEnabled;
	Fresh.Generation = ++Generation;
	Slot = MoveTemp(Fresh);
	Bike.Reset(Slot.Generation);
	RecentBikeStates.Reset();
}

void FFishingBleHub::Fail(double Now, const FString& Error)
{
	const int32 Delay = FMath::Clamp(2 * Slot.RetrySeconds, 3, 24);
	ResetSlot();
	Slot.Error = Error;
	Slot.RetrySeconds = Delay;
	Slot.RetryAt = Now + Delay;
	UE_LOG(LogFishing, Warning, TEXT("[BLE] Bike retry in %ds: %s"), Delay, *Error);
}

void FFishingBleHub::Receive(const FFishingBleEvent& Event)
{
	const uint16 Id = Event.Characteristic;
	const bool bNotify = Event.Kind == EFishingBleEvent::Notify;
	if (!FMath::IsFinite(Event.TimeSec) || Event.TimeSec < 0 || Id != FishingBle::StateId)
	{
		++Slot.Rejected;
		return;
	}
	++Slot.Packets;
	if (bNotify) { ++Slot.Notifications; }
	Slot.LastPacket = FMath::Max(Slot.LastPacket, Event.TimeSec);
	if (CaptureUntil > 0 && Event.TimeSec >= CaptureFrom && Event.TimeSec <= CaptureUntil)
	{
		const FString Hex = BytesToHex(Event.Data.GetData(), Event.Data.Num());
		UE_LOG(LogFishing, Display, TEXT("[BLE.Raw] Bike gen=%u %s %04X t=%.6f n=%llu len=%d hex=%s"),
			Slot.Generation, bNotify ? TEXT("notify") : TEXT("read"),
			static_cast<uint32>(Id), Event.TimeSec, Slot.Packets, Event.Data.Num(), *Hex);
	}
	/** @brief 通知が先着した場合、遅れて完了した初読で状態を巻き戻さない（受理されたイベントのみ記録）。 */
	if (!bNotify && Slot.bSampleAccepted) { return; }
	if (!Bike.Feed(Event.Data, Event.TimeSec))
	{
		++Slot.Rejected;
		return;
	}
	Slot.bSampleAccepted = true;
	++Slot.Payloads;
	if (RecentBikeStates.Num() >= 8) { RecentBikeStates.RemoveAt(0); }
	RecentBikeStates.Add(Event.Data[0]);
}

void FFishingBleHub::Tick(double Now)
{
	PollScan(Now);
	if (Slot.bEnabled && !Slot.Binding.Id.IsEmpty() && Now >= Slot.RetryAt)
	{
		if (!Slot.Transport)
		{
			Slot.Transport = Factory();
			if (Slot.Transport)
			{
				Slot.Deadline = Now + 105;
				Slot.Transport->Connect(Slot.Binding.Id);
			}
			else { Fail(Now, TEXT("Backend unavailable")); }
		}

		FFishingBleEvent Event;
		for (int32 Budget = 512; Slot.Transport && Budget > 0 && Slot.Transport->Poll(Event); --Budget)
		{
			if (!Event.DeviceId.IsEmpty() && !Event.DeviceId.Equals(Slot.Binding.Id, ESearchCase::IgnoreCase))
			{
				++Slot.Rejected;
				continue;
			}
			switch (Event.Kind)
			{
			case EFishingBleEvent::Linked:
				Slot.bLinked = true;
				break;
			case EFishingBleEvent::Subscribed:
				if (Event.Characteristic == FishingBle::StateId)
				{
					Slot.bSubscribed = true;
					Slot.Error.Reset();
					Slot.RetrySeconds = 0;
				}
				break;
			case EFishingBleEvent::Read:
			case EFishingBleEvent::Notify:
				Receive(Event);
				break;
			case EFishingBleEvent::Failed:
			case EFishingBleEvent::Disconnected:
				Fail(Now, Event.Error.IsEmpty() ? TEXT("Disconnected") : Event.Error);
				break;
			default: break;
			}
		}
		if (Slot.Transport && !Slot.Ready() && Now >= Slot.Deadline)
		{
			Fail(Now, TEXT("Subscription timeout"));
		}
	}
	if (CaptureUntil > 0 && Now >= CaptureUntil)
	{
		if (Slot.bEnabled) { UE_LOG(LogFishing, Display, TEXT("%s"), *Status()); }
		CaptureUntil = 0;
		UE_LOG(LogFishing, Display, TEXT("[BLE.Raw] end t=%.6f"), Now);
	}
}

FBicycleMotionSnapshotCore FFishingBleHub::Motion(double Now) const
{
	if (Slot.Ready()) { return Bike.Snapshot(Now); }
	FBicycleMotionSnapshotCore Empty;
	Empty.Generation = Slot.Generation;
	return Empty;
}

FBicycleDrainResult FFishingBleHub::Drain(double Now)
{
	if (Slot.Ready())
	{
		auto Result = Bike.Drain(Now);
		if (CaptureUntil > Now)
		{
			for (const auto& Event : Result.Events)
			{
				UE_LOG(LogFishing, Display, TEXT("[BLE.Cycle] Bike gen=%u dir=%d rawRPM=%.2f measuring=%d"),
					Event.Generation, static_cast<int32>(Event.Dir), Event.GetRpm(), Event.IsMeasuring());
			}
		}
		return Result;
	}
	FBicycleDrainResult Empty;
	Empty.Generation = Slot.Generation;
	Empty.Snapshot.Generation = Empty.Generation;
	return Empty;
}

FString FFishingBleHub::Status() const
{
	const double Age = Slot.LastPacket < 0 ? -1 : FPlatformTime::Seconds() - Slot.LastPacket;
	const auto Snapshot = Motion(FPlatformTime::Seconds());
	const FString Value = FString::Printf(TEXT("State=%d +%lld -%lld RawRPM=%.1f Drops=%d"), Snapshot.bValid, Snapshot.ForwardCycles,
		Snapshot.ReverseCycles, Snapshot.Rpm, Bike.GetDroppedCycleEventCount());
	return FString::Printf(TEXT("[BLE] Bike %s %s sub=%d/1 gen=%u rx=%llu notify=%llu nonempty=%llu bad=%llu age=%.2f %s %s"),
		*Slot.Binding.Tail, Slot.Stage(), Slot.bSubscribed,
		Slot.Generation, Slot.Packets, Slot.Notifications, Slot.Payloads, Slot.Rejected, Age, *Value, *Slot.Error);
}

TArray<FFishingBleDebugLine> FFishingBleHub::DebugLines(double Now, bool bInvertBike, int32 BikeCyclesPerRev) const
{
	TArray<FFishingBleDebugLine> Lines;
	Lines.Reserve(4);
	const FString CaptureText = (CaptureUntil > 0.0 && Now < CaptureUntil)
		? FString::Printf(TEXT("記録中(残%.1fs)"), CaptureUntil - Now)
		: TEXT("停止中");
	const FColor Color = !Slot.bEnabled || Slot.Binding.Id.IsEmpty() ? FColor::Silver :
		Slot.Ready() ? FColor::Green : Slot.Transport ? FColor::Yellow : FColor::Red;
	Lines.Add({Color, FString::Printf(TEXT("[BLE Bike %s] %s sub=%d/1 | Capture:%s | Invert=%d Cycles/rev=%d"),
		*Slot.Binding.Tail, Slot.Stage(), Slot.bSubscribed, *CaptureText, bInvertBike ? 1 : 0, FMath::Clamp(BikeCyclesPerRev, 1, 64))});
	FString Detail = Slot.Error;
	if (Slot.RetryAt > Now)
	{
		Detail += FString::Printf(TEXT(" | 再試行まで %.1fs"), Slot.RetryAt - Now);
	}
	Lines.Add({Color, FString::Printf(TEXT("[BLE] rx=%llu notify=%llu bad=%llu %s"),
		Slot.Packets, Slot.Notifications, Slot.Rejected, *Detail)});

	const FBicycleMotionSnapshotCore Snap = Motion(Now);
	FString BikeHistory;
	for (int32 Idx = 0; Idx < RecentBikeStates.Num(); ++Idx)
	{
		if (Idx > 0) { BikeHistory += TEXT("->"); }
		BikeHistory += FString::Printf(TEXT("%02X"), static_cast<uint32>(RecentBikeStates[Idx]));
	}
	const FString LatestByteText = RecentBikeStates.IsEmpty()
		? TEXT("--")
		: FString::Printf(TEXT("%02X"), static_cast<uint32>(RecentBikeStates.Last()));
	const TCHAR* PhaseText = TEXT("未受信");
	if (Snap.bValid)
	{
		switch (Snap.Phase)
		{
		case EBicycleMotionPhase::Measuring: PhaseText = TEXT("測定中"); break;
		case EBicycleMotionPhase::Forward:   PhaseText = TEXT("物理正"); break;
		case EBicycleMotionPhase::Reverse:   PhaseText = TEXT("物理逆"); break;
		default:                             PhaseText = TEXT("静止"); break;
		}
	}
	Lines.Add({
		Snap.bValid ? FColor::Orange : FColor::Silver,
		FString::Printf(TEXT("[BLE Bike生値] D4BD最新=%s 履歴=[%s] | %s 物理:+%lld -%lld 辺=%lld RawRPM=%.1f 破棄=%d"),
			*LatestByteText, BikeHistory.IsEmpty() ? TEXT("--") : *BikeHistory, PhaseText,
			Snap.ForwardCycles, Snap.ReverseCycles, Snap.NetEdges, Snap.Rpm, Bike.GetDroppedCycleEventCount())
	});

	FString ScanLine;
	FColor ScanColor = FColor::White;
	if (Scanner)
	{
		ScanColor = FColor::Yellow;
		ScanLine = FString::Printf(TEXT("[BLE 探索] 探索中... 検出=%d"), Devices.Num());
	}
	else if (!Devices.IsEmpty())
	{
		ScanLine = FString::Printf(TEXT("[BLE 探索] 検出=%d:"), Devices.Num());
		for (int32 Idx = 0; Idx < Devices.Num(); ++Idx)
		{
			const FString Tail = Devices[Idx].Tail.IsEmpty() ? TEXT("--:--") : Devices[Idx].Tail;
			ScanLine += FString::Printf(TEXT(" [%d]%s"), Idx + 1, *Tail);
		}
		ScanLine += TEXT(" | Fishing.BLE Bind Bike <番号>");
	}
	else
	{
		ScanLine = TEXT("[BLE 操作] Fishing.BLE Scan | Fishing.BLE Capture 30 | Fishing.BLE Status");
	}
	Lines.Add({ ScanColor, MoveTemp(ScanLine) });

	return Lines;
}

void FFishingBleHub::PollScan(double Now)
{
	if (!Scanner) { return; }
	FFishingBleEvent Event;
	while (Scanner->Poll(Event))
	{
		if (Event.Kind == EFishingBleEvent::Found && !Event.DeviceId.IsEmpty())
		{
			FFishingBleIdentity Device{Event.DeviceId, Event.Tail};
			if (ReservedDevice.Matches(Device)) { continue; }
			if (!Devices.ContainsByPredicate([&](const FFishingBleIdentity& D) { return D.Matches(Device); }))
			{
				Devices.Add(Device);
				UE_LOG(LogFishing, Display, TEXT("[BLE] %d BicycleDevice %s advertised"), Devices.Num(), *Device.Tail);
			}
		}
		else if (Event.Kind == EFishingBleEvent::ScanDone)
		{
			if (Slot.Ready() && !Devices.ContainsByPredicate(
				[&](const FFishingBleIdentity& D) { return D.Matches(Slot.Binding); }))
			{
				Devices.Add(Slot.Binding);
				UE_LOG(LogFishing, Display, TEXT("[BLE] %d BicycleDevice %s connected"), Devices.Num(), *Slot.Binding.Tail);
			}
			UE_LOG(LogFishing, Display, TEXT("[BLE] Scan done: %d"), Devices.Num());
			Scanner->Stop();
			Scanner.Reset();
			return;
		}
		else if (Event.Kind == EFishingBleEvent::Failed) { ScanDeadline = 0; break; }
	}
	if (Now >= ScanDeadline)
	{
		UE_LOG(LogFishing, Warning, TEXT("[BLE] Scan failed or timed out: %s"), *Event.Error);
		Devices.Reset();
		Scanner->Stop();
		Scanner.Reset();
	}
}

void FFishingBleHub::Command(const TArray<FString>& Args)
{
	if (Args.Num() == 1 && Args[0].Equals(TEXT("Scan"), ESearchCase::IgnoreCase))
	{
		if (Scanner) { return; }
		Devices.Reset();
		Scanner = Factory();
		ScanDeadline = FPlatformTime::Seconds() + 20;
		if (Scanner) { Scanner->Scan(); }
		else { UE_LOG(LogFishing, Warning, TEXT("[BLE] Scan unavailable: backend not initialized")); }
		return;
	}
	if (Args.Num() == 2 && Args[0].Equals(TEXT("Capture"), ESearchCase::IgnoreCase))
	{
		int32 Seconds = 0;
		if (!LexTryParseString(Seconds, *Args[1]) || Seconds < 1 || Seconds > 120) { return; }
		CaptureFrom = FPlatformTime::Seconds();
		CaptureUntil = CaptureFrom + Seconds;
		UE_LOG(LogFishing, Display, TEXT("[BLE.Raw] start %s t=%.6f duration=%d"), *FDateTime::Now().ToString(), CaptureFrom, Seconds);
		return;
	}
	if (Args.Num() >= 2 && Args[1].Equals(TEXT("Bike"), ESearchCase::IgnoreCase))
	{
		int32 N = 0;
		const bool bClear = Args.Num() == 2 && Args[0].Equals(TEXT("Clear"), ESearchCase::IgnoreCase);
		const bool bBind = Args.Num() == 3 && Args[0].Equals(TEXT("Bind"), ESearchCase::IgnoreCase)
			&& !Scanner && Args[2].IsNumeric() && LexTryParseString(N, *Args[2]) && N > 0 && N <= Devices.Num();
		if (bBind || bClear)
		{
			if (Bind(bClear ? FFishingBleIdentity{} : Devices[N-1]))
			{
				UE_LOG(LogFishing, Display, TEXT("%s"), *Status());
			}
			else { UE_LOG(LogFishing, Warning, TEXT("[BLE] Duplicate device or local save failed")); }
			return;
		}
	}
	UE_LOG(LogFishing, Display, TEXT("Fishing.BLE Scan | Bind Bike <index> | Clear Bike | Capture <1-120> | Status"));
}
