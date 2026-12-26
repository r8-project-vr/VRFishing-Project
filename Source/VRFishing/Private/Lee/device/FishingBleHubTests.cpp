#include "Lee/device/FishingBleHub.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Lee/component/BicycleBridgeComponent.h"
#include "Lee/component/FishingBicycleDriveTestsHelper.h"
#include "Lee/device/FishingWiredDeviceSubsystem.h"
#include "Misc/ScopeExit.h"
#include "Tanimura/Actor/VRPawn.h"
#include "Tanimura/Component/FishingReelStateComponent.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"

namespace FishingBleTest
{
	/** @brief 実機に触れず、破棄済みの接続にも遅延イベントを注入できる。 */
	struct FBus
	{
		TArray<FFishingBleEvent> Pending;
		FString Id;
		bool bStopped = false;

		void Push(EFishingBleEvent Kind, uint16 Id16 = 0, int32 Byte = -1, double Time = 1.0)
		{
			auto& E = Pending.AddDefaulted_GetRef();
			E.Kind = Kind;
			E.Characteristic = Id16;
			E.TimeSec = Time;
			if (Byte >= 0) { E.Data.Add(static_cast<uint8>(Byte)); }
		}

		void Subscribe()
		{
			Push(EFishingBleEvent::Linked);
			Push(EFishingBleEvent::Subscribed, 0xD4BD);
		}
	};

	class FFake final : public IFishingBleTransport
	{
	public:
		explicit FFake(TSharedRef<FBus> InBus) : Bus(InBus) {}
		void Scan() override {}
		void Connect(const FString& DeviceId) override { Bus->Id = DeviceId; }
		void Stop() override { Bus->bStopped = true; }
		bool Poll(FFishingBleEvent& Out) override
		{
			if (Bus->Pending.IsEmpty()) { return false; }
			Out = MoveTemp(Bus->Pending[0]);
			Bus->Pending.RemoveAt(0);
			return true;
		}
	private:
		TSharedRef<FBus> Bus;
	};

	struct FFixture
	{
		uint32 Generation = 0;
		TArray<TSharedRef<FBus>> Buses;
		FFishingBleHub Hub{Generation, true, FString(), [this]() -> TUniquePtr<IFishingBleTransport>
		{
			auto Bus = MakeShared<FBus>();
			Buses.Add(Bus);
			return MakeUnique<FFake>(Bus);
		}};

		void Scan(bool bReverse)
		{
			Hub.Command({TEXT("Scan")});
			for (int32 I = 0; I < 2; ++I)
			{
				auto& E = Buses.Last()->Pending.AddDefaulted_GetRef();
				E.Kind = EFishingBleEvent::Found;
				E.DeviceId = (I == 0) != bReverse ? TEXT("fake-A") : TEXT("fake-B");
				E.Tail = TEXT("00:00");
			}
			Buses.Last()->Push(EFishingBleEvent::ScanDone);
			Hub.Tick(0);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFishingBleBindTest, "VRFishing.BleHub.BindingOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFishingBleBindTest::RunTest(const FString&)
{
	FishingBleTest::FFixture F;
	F.Scan(false);
	F.Hub.Command({TEXT("Bind"), TEXT("Bike"), TEXT("1")});
	F.Hub.Tick(0);
	if (!TestEqual(TEXT("One connection plus scanner"), F.Buses.Num(), 2)) { return false; }
	TestEqual(TEXT("First scan binds fake-A"), F.Buses[1]->Id, FString(TEXT("fake-A")));
	F.Scan(true);
	F.Hub.Command({TEXT("Bind"), TEXT("Bike"), TEXT("1")});
	F.Hub.Tick(1);
	if (!TestEqual(TEXT("Two scans and two connections"), F.Buses.Num(), 4)) { return false; }
	TestTrue(TEXT("Previous bike connection stopped"), F.Buses[1]->bStopped);
	TestEqual(TEXT("Bike reassigned after reverse scan"), F.Buses[3]->Id, FString(TEXT("fake-B")));
	F.Hub.Command({TEXT("Clear"), TEXT("Bike")});
	TestTrue(TEXT("Clear stops active bike transport"), F.Buses[3]->bStopped);
	TestTrue(TEXT("Cleared bike returns to idle"), F.Hub.State() == EFishingWiredDeviceState::Idle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFishingBleIsolationTest, "VRFishing.BleHub.Isolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFishingBleIsolationTest::RunTest(const FString&)
{
	FishingBleTest::FFixture F;
	F.Hub.Bind({TEXT("bike"), TEXT("BB")});
	F.Hub.Tick(0);
	if (F.Buses.Num() != 1) { return false; }
	auto B = F.Buses[0];
	B->Push(EFishingBleEvent::Linked);
	F.Hub.Tick(0.5);
	TestTrue(TEXT("Link alone is insufficient"), F.Hub.State() == EFishingWiredDeviceState::Connecting);
	B->Push(EFishingBleEvent::Subscribed, 0xD4BD);
	B->Push(EFishingBleEvent::Notify, 0xD4BD, 0);
	B->Push(EFishingBleEvent::Read, 0xD4BD, 3, 1.1);
	B->Push(EFishingBleEvent::Notify, 0xD4BD, 1, 1.2);
	B->Push(EFishingBleEvent::Notify, 0xD4BD, 3, 1.3);
	B->Push(EFishingBleEvent::Notify, 0xD4BD, 2, 1.4);
	B->Push(EFishingBleEvent::Notify, 0xD4BD, 0, 1.5);
	F.Hub.Tick(1.5);
	const auto D = F.Hub.Drain(1.5);
	TestEqual(TEXT("Late read ignored"), D.Snapshot.StateFrameCount, 5u);
	TestEqual(TEXT("Bike cycle completed"), D.Events.Num(), 1);
	TestTrue(TEXT("Idle still subscribed"), F.Hub.State() == EFishingWiredDeviceState::Connected);
	TestEqual(TEXT("Generation stable"), F.Hub.Drain(5).Generation, D.Generation);
	F.Hub.ResetWorld();
	B->Subscribe();
	F.Hub.Tick(6);
	TestTrue(TEXT("World boundary"), B->bStopped && F.Hub.Drain(6).Generation != D.Generation);
	TestFalse(TEXT("No stale snapshot"), F.Hub.Motion(6).bValid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFishingBleLifetimeTest, "VRFishing.BleHub.Lifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFishingBleLifetimeTest::RunTest(const FString&)
{
	for (int32 I = 0; I < 4; ++I)
	{
		TSharedPtr<FishingBleTest::FBus> Late;
		{
			FishingBleTest::FFixture F;
			F.Hub.Bind({TEXT("bike"), TEXT("BB")});
			F.Hub.Tick(1);
			if (F.Buses.IsEmpty()) { return false; }
			Late = F.Buses[0];
			Late->Subscribe();
			F.Hub.Tick(2);
			TestTrue(TEXT("Bike connected"), F.Hub.State() == EFishingWiredDeviceState::Connected);
		}
		TestTrue(TEXT("Teardown"), Late->bStopped);
		Late->Push(EFishingBleEvent::Notify, 0xD4BD, 2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFishingBleRetryTest, "VRFishing.BleHub.RetryBackoff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFishingBleRetryTest::RunTest(const FString&)
{
	FishingBleTest::FFixture F;
	F.Hub.Bind({TEXT("bike"), TEXT("BB")});
	F.Hub.Tick(0);
	F.Buses.Last()->Push(EFishingBleEvent::Failed);
	F.Hub.Tick(1);
	F.Hub.Tick(3.9);
	TestEqual(TEXT("No early retry"), F.Buses.Num(), 1);
	F.Hub.Tick(4);
	TestEqual(TEXT("First retry"), F.Buses.Num(), 2);
	F.Buses.Last()->Push(EFishingBleEvent::Failed);
	F.Hub.Tick(5);
	F.Hub.Tick(10);
	TestEqual(TEXT("Second delay doubles"), F.Buses.Num(), 2);
	F.Hub.Tick(11);
	F.Buses.Last()->Subscribe();
	F.Hub.Tick(12);
	F.Buses.Last()->Push(EFishingBleEvent::Disconnected);
	F.Hub.Tick(13);
	F.Hub.Tick(16);
	TestEqual(TEXT("Successful subscription resets delay"), F.Buses.Num(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFishingBlePersistenceTest, "VRFishing.BleHub.PersistenceAndDuplicateIni",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFishingBlePersistenceTest::RunTest(const FString&)
{
	const FString TempIni = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Temp"), TEXT("BleHubPersistenceTest.ini"));
	IFileManager::Get().Delete(*TempIni, false, true, true);

	const FString ArmId = TEXT("BluetoothLE#BluetoothLE30:e3:a4:93:1d:c6-10:bd:a3:b1:8f:02");
	const FString BikeId = TEXT("BluetoothLE#BluetoothLE30:e3:a4:93:1d:c6-58:e6:c5:19:34:4a");

	uint32 Gen = 0;
	{
		FFishingBleHub Hub(Gen, true, TempIni, []() -> TUniquePtr<IFishingBleTransport>
		{
			return MakeUnique<FishingBleTest::FFake>(MakeShared<FishingBleTest::FBus>());
		});
		TestTrue(TEXT("Persist Bike binding"), Hub.Bind({BikeId, TEXT("34:4A")}));
	}

	{
		TArray<TSharedRef<FishingBleTest::FBus>> Buses;
		FFishingBleHub Reloaded(Gen, true, TempIni, [&Buses]() -> TUniquePtr<IFishingBleTransport>
		{
			auto Bus = MakeShared<FishingBleTest::FBus>();
			Buses.Add(Bus);
			return MakeUnique<FishingBleTest::FFake>(Bus);
		});
		Reloaded.Tick(1.0);
		if (!TestEqual(TEXT("Reloaded bike binding"), Buses.Num(), 1)) { return false; }
		TestEqual(TEXT("Bike ID preserved with hash/colon"), Buses[0]->Id, BikeId);
	}

	// 旧設定の手部 ID と重複する不正 INI は自転車側を破棄して誤接続しない
	{
		FConfigFile Corrupt;
		Corrupt.SetString(TEXT("Arm"), TEXT("Id"), *ArmId);
		Corrupt.SetString(TEXT("Arm"), TEXT("Tail"), TEXT("8F:02"));
		Corrupt.SetString(TEXT("Bike"), TEXT("Id"), *ArmId.ToUpper());
		Corrupt.SetString(TEXT("Bike"), TEXT("Tail"), TEXT("8F:02"));
		TestTrue(TEXT("Write corrupt INI"), Corrupt.Write(TempIni, false));

		TArray<TSharedRef<FishingBleTest::FBus>> Buses;
		FFishingBleHub Checked(Gen, true, TempIni, [&Buses]() -> TUniquePtr<IFishingBleTransport>
		{
			auto Bus = MakeShared<FishingBleTest::FBus>();
			Buses.Add(Bus);
			return MakeUnique<FishingBleTest::FFake>(Bus);
		});
		Checked.Tick(1.0);
		TestEqual(TEXT("Duplicate INI starts no connections"), Buses.Num(), 0);
		TestTrue(TEXT("Bike unbound after duplicate INI"), Checked.State() == EFishingWiredDeviceState::Idle);
		TestFalse(TEXT("Reject binding reserved arm device"), Checked.Bind({ArmId.ToUpper(), TEXT("8F:02")}));
	}

	IFileManager::Get().Delete(*TempIni, false, true, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFishingBleOverflowInvalidTest, "VRFishing.BleHub.OverflowAndInvalidPacket",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFishingBleOverflowInvalidTest::RunTest(const FString&)
{
	FishingBleTest::FFixture F;
	F.Hub.Bind({TEXT("bike"), TEXT("34:4A")});
	F.Hub.Tick(0.0);
	if (!TestEqual(TEXT("One transport"), F.Buses.Num(), 1)) { return false; }

	auto B = F.Buses[0];
	B->Subscribe();

	// 誤ったデバイス ID、書込専用 D4BC、非 D4BD、空ペイロードを混在投入
	{
		auto& WrongDev = B->Pending.AddDefaulted_GetRef();
		WrongDev.Kind = EFishingBleEvent::Notify;
		WrongDev.DeviceId = TEXT("hand");
		WrongDev.Characteristic = 0xD4BD;
		WrongDev.TimeSec = 1.0;
		WrongDev.Data.Add(0x01);
	}
	B->Push(EFishingBleEvent::Notify, 0xD4BC, 0x01, 1.1);
	B->Push(EFishingBleEvent::Notify, 0xD4B9, 0x01, 1.2);
	B->Push(EFishingBleEvent::Notify, 0xD4BD, -1, 1.3);
	F.Hub.Tick(1.4);
	TestFalse(TEXT("Invalid bike packets leave snapshot invalid"), F.Hub.Motion(1.4).bValid);
	TestTrue(TEXT("Bike still subscribed"), F.Hub.State() == EFishingWiredDeviceState::Connected);

	// キュー溢れ Failed で切断状態へ遷移し、エラーを記録して再試行へ進む
	{
		auto& Overflow = B->Pending.AddDefaulted_GetRef();
		Overflow.Kind = EFishingBleEvent::Failed;
		Overflow.Error = TEXT("BLE event queue overflow (capacity=512)");
		Overflow.TimeSec = 2.0;
	}
	F.Hub.Tick(2.1);
	TestTrue(TEXT("Bike disconnected on overflow"), F.Hub.State() == EFishingWiredDeviceState::Disconnected);
	TestTrue(TEXT("Bike status reports overflow"), F.Hub.Status().Contains(TEXT("overflow")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFishingBleDebugOverlayTest, "VRFishing.BleHub.DebugOverlayLines",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFishingBleDebugOverlayTest::RunTest(const FString&)
{
	FishingBleTest::FFixture F;
	F.Scan(false);
	F.Hub.Bind({TEXT("bike"), TEXT("34:4A")});
	F.Hub.Tick(0.0);
	if (!TestEqual(TEXT("Scanner plus bike slot"), F.Buses.Num(), 2)) { return false; }

	auto B = F.Buses[1];
	B->Subscribe();
	const uint8 Measured[] = { 0x00, 0x01, 0x03, 0x02, 0x00 };
	for (int32 I = 0; I < 5; ++I)
	{
		B->Push(I == 0 ? EFishingBleEvent::Read : EFishingBleEvent::Notify, 0xD4BD, Measured[I], 1.0 + 0.1 * I);
	}
	F.Hub.Tick(1.5);

	const TArray<FFishingBleDebugLine> Lines = F.Hub.DebugLines(1.5, true, 2);
	if (!TestEqual(TEXT("Four debug overlay lines"), Lines.Num(), 4)) { return false; }
	TestTrue(TEXT("Bike header line"), Lines[0].Text.Contains(TEXT("34:4A"))
		&& Lines[0].Text.Contains(TEXT("Subscribed"))
		&& Lines[0].Text.Contains(TEXT("Invert=1"))
		&& Lines[0].Text.Contains(TEXT("Cycles/rev=2")));
	TestTrue(TEXT("Bike counters line"), Lines[1].Text.Contains(TEXT("rx=5")) && Lines[1].Text.Contains(TEXT("notify=4")));
	TestTrue(TEXT("Bike raw sequence trace"), Lines[2].Text.Contains(TEXT("00->01->03->02->00")) && Lines[2].Text.Contains(TEXT("+1 -0")));
	TestTrue(TEXT("Scan summary line"), Lines[3].Text.Contains(TEXT("[1]00:00")));

	// 切断時の再試行カウントダウン表示
	B->Push(EFishingBleEvent::Disconnected, 0, -1, 2.0);
	F.Hub.Tick(2.0);
	const TArray<FFishingBleDebugLine> RetryLines = F.Hub.DebugLines(2.5, true, 2);
	TestTrue(TEXT("Retry state displayed"), RetryLines[0].Text.Contains(TEXT("Retry")));
	TestTrue(TEXT("Retry countdown displayed"), RetryLines[1].Text.Contains(TEXT("2.5s")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFishingBleFootTest, "VRFishing.BleHub.FootOnlyReplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFishingBleFootTest::RunTest(const FString&)
{
	const FFishingBleIdentity Arm{TEXT("BluetoothLE#BluetoothLE00:11:22:33:44:55-aa:bb:cc:dd:8f:02"), TEXT("8F:02")};
	const FFishingBleIdentity Bike{TEXT("AA:BB:CC:DD:34:4A"), TEXT("34:4A")};
	TestTrue(TEXT("Legacy ID matches advertisement"), Arm.Matches({TEXT("AA:BB:CC:DD:8F:02"), Arm.Tail}));
	TestFalse(TEXT("Same tail is insufficient"), Bike.Matches({TEXT("11:22:33:44:34:4A"), Bike.Tail}));
	TestEqual(TEXT("Reject short ID"), FishingBle::DeviceAddress(Bike.Tail), uint64(0));

	const FString TempIni = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Temp"), TEXT("BleHubFootOnlyTest.ini"));
	IFileManager::Get().Delete(*TempIni, false, true, true);
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*TempIni, false, true, true); };
	{
		FConfigFile Seed;
		Seed.SetString(TEXT("Arm"), TEXT("Id"), *Arm.Id);
		Seed.SetString(TEXT("Arm"), TEXT("Tail"), *Arm.Tail);
		TestTrue(TEXT("Seed reserved arm ID"), Seed.Write(TempIni, false));
	}

	uint32 Generation = 0;
	int32 Connections = 0;
	auto Bus = MakeShared<FishingBleTest::FBus>();
	FFishingBleHub Hub(Generation, true, TempIni, [&]() -> TUniquePtr<IFishingBleTransport>
	{
		++Connections;
		return MakeUnique<FishingBleTest::FFake>(Bus);
	});
	TestFalse(TEXT("Cannot assign saved hand to bike"), Hub.Bind({TEXT("AA:BB:CC:DD:8F:02"), Arm.Tail}));
	TestTrue(TEXT("Bind bike device"), Hub.Bind(Bike));
	Hub.Tick(0);
	TestEqual(TEXT("Only one transport"), Connections, 1);
	TestEqual(TEXT("Only bike opened"), Bus->Id, Bike.Id);
	Bus->Subscribe();
	Bus->Push(EFishingBleEvent::Read, 0xD4BD, 0, 1.0);
	FBicycleMotionDecoder Wired;
	Wired.Reset();
	Wired.Feed(1.0, 0);

	/** @brief 2026-12-26 の実測通知。最初の通知を基準とし、ミリ秒単位で同時刻の順序も維持する。 */
	constexpr struct { int32 Ms; uint8 State; } Samples[] = {
		{0,2}, {1,3}, {180,1}, {181,0}, {240,1}, {241,3}, {300,2}, {420,3}, {540,2}, {840,3},
		{901,2}, {960,3}, {960,2}, {1020,3}, {1020,2}, {1080,3}, {1081,2}, {1140,3}, {1141,2}, {1201,3},
		{1561,1}, {1621,3}, {1680,1}, {1739,3}, {1740,1}, {1860,3}, {1861,2}, {1920,3}, {1921,2}, {1980,3},
		{1981,2}, {2041,3}, {2101,2}, {2101,3}, {2160,2}, {2161,3}, {2220,2}, {2221,3}, {2280,1}, {2280,0},
		{2340,1}, {2341,0}, {2400,1}, {2401,0}, {2460,1}, {2520,0}, {2520,1}, {2580,0}, {2640,1}, {2640,0},
		{2700,1}, {2700,0}, {2760,1}, {2760,0}, {2820,2}, {2821,0}, {2880,2}, {3060,3}, {3060,2}, {3120,3},
		{3180,2}, {3240,3}, {3900,2}, {4020,3}, {4200,1}, {4200,3}, {4260,1}, {4260,3}, {4319,1}, {4561,3},
		{4620,2}, {4860,3}, {5280,1}, {5401,3}, {5940,1}, {6900,3}, {7380,2}, {7380,3}, {7440,2}, {7440,3},
		{7500,2}, {7560,3}, {7561,2}, {7620,3}, {7980,2}, {8100,0}, {8101,2}, {8160,0}, {8580,2}, {8700,0},
		{8761,2}, {8820,0}, {8821,2}, {9481,3}, {9900,2}, {9960,3}, {9961,2}, {10260,3}, {10564,2}, {10620,0},
		{10680,1}, {10740,0}, {10741,1}, {10800,0}, {10801,1}, {10860,0}, {10861,1}, {10920,0}, {10921,1}, {10980,0},
		{10981,1}, {11040,0}, {11100,1}, {11100,0}, {11160,1}, {11160,0}, {11220,2}, {11461,0}, {11520,2}, {11640,0},
		{11880,2}, {12000,0}, {12120,2}, {12361,0}, {12600,1}, {12601,0}, {12660,1}, {12660,0}, {12720,1}, {12720,0},
		{12900,2}, {13320,3}, {13321,2}, {13380,3}, {13380,2}, {13440,3}, {13440,2}, {13500,0}, {13561,2}, {13741,3},
		{13920,2}, {13921,3}, {13980,2}, {14040,3}, {14041,2}, {14100,3}, {14161,2}, {14161,3}, {14280,2}, {14281,3},
		{14340,2}, {14460,3}, {14821,2}, {14880,0}, {15361,2}, {15661,3}, {15781,2}, {15900,0}, {16500,2}, {16560,3},
		{16621,2}, {16680,0}, {16801,2}, {16801,0}, {16860,2}, {17280,0}, {17460,2}, {17580,0}, {38461,1}, {38520,0}
	};
	int32 Cycles = 0;
	for (const auto& Sample : Samples)
	{
		const double Time = 2.0 + Sample.Ms * 0.001;
		Bus->Push(EFishingBleEvent::Notify, 0xD4BD, Sample.State, Time);
		Hub.Tick(Time);
		Wired.Feed(Time, Sample.State);
		const auto Drain = Hub.Drain(Time);
		const auto Ref = Wired.MakeSnapshot(Time);
		TestEqual(TEXT("Physical RPM"), Drain.Snapshot.Rpm, Ref.Rpm);
		TestEqual(TEXT("Net edges"), Drain.Snapshot.NetEdges, Ref.NetEdges);
		FBicycleCycleEvent Expected[2];
		const int32 Count = Wired.DrainCycleEvents(Expected, 2);
		if (!TestEqual(TEXT("Cycle count"), Drain.Events.Num(), Count)) { return false; }
		for (int32 I = 0; I < Count; ++I)
		{
			TestEqual(TEXT("Direction"), Drain.Events[I].Dir, Expected[I].Dir);
			TestEqual(TEXT("Timestamp"), Drain.Events[I].DeviceTimeSec, Expected[I].TimestampSec);
			TestEqual(TEXT("Interval"), Drain.Events[I].AvgIntervalSec, Expected[I].AvgIntervalSec);
			++Cycles;
		}
	}
	TestTrue(TEXT("Real trace completed cycles"), Cycles > 0);
	TestEqual(TEXT("Foot only overlay"), Hub.DebugLines(41.0, true, 2).Num(), 4);
	AddInfo(FString::Printf(TEXT("Foot replay: %d notifications, %d physical cycles"), int32(UE_ARRAY_COUNT(Samples)), Cycles));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFishingBleReelTest, "VRFishing.BleHub.FootToReel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFishingBleReelTest::RunTest(const FString&)
{
	/** @brief 通信層のみを差し替え、実際のサブシステム、ブリッジ、リールを通して検証する。 */
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Transient world"), World)) { return false; }
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AVRPawn* Pawn = World->SpawnActor<AVRPawn>();
	if (!TestNotNull(TEXT("Native pawn"), Pawn)) { return false; }
	auto* Reel = Pawn->FindComponentByClass<UFishingReelStateComponent>();
	if (!TestNotNull(TEXT("Native reel"), Reel)) { return false; }
	auto* Bridge = NewObject<UBicycleBridgeComponent>(Pawn);
	auto* Sink = NewObject<UTestRpmSink>();
	Reel->OnRPMCalculated.AddDynamic(Sink, &UTestRpmSink::OnRpm);
	Reel->Activate(true);
	auto* Subsystem = NewObject<UFishingWiredDeviceSubsystem>(NewObject<UGameInstance>());
	auto Bus = MakeShared<FishingBleTest::FBus>();
	Subsystem->Ble = MakeShared<FFishingBleHub>(Subsystem->BleGeneration, true, FString(),
		[Bus]() -> TUniquePtr<IFishingBleTransport> { return MakeUnique<FishingBleTest::FFake>(Bus); });
	auto& Hub = *Subsystem->Ble;
	Hub.Bind({TEXT("bike"), TEXT("34:4A")});
	double Time = FPlatformTime::Seconds() - 6.0;
	Bus->Subscribe();
	Bus->Push(EFishingBleEvent::Read, 0xD4BD, 0, Time);
	Hub.Tick(Time);
	Bridge->TickDevice(Subsystem, Pawn, 0.0f);

	auto Cycle = [&](bool bReverse)
	{
		const int32 States[] = {0, 2, 3, 1, 0};
		for (int32 I = 1; I <= 4; ++I)
		{
			Time += 0.15;
			Bus->Push(EFishingBleEvent::Notify, 0xD4BD, States[bReverse ? I : 4 - I], Time);
		}
		Hub.Tick(Time);
		Bridge->TickDevice(Subsystem, Pawn, 0.0f);
	};
	Cycle(true);
	TestEqual(TEXT("One pulse is half a turn"), Reel->GetCurrentRevolutionCount(), 0);
	Cycle(true);
	TestEqual(TEXT("Two reverse physical cycles reel once"), Reel->GetCurrentRevolutionCount(), 1);
	TestEqual(TEXT("One speed update"), Sink->BroadcastCount, 1);
	TestEqual(TEXT("100 raw RPM yields 50 reel RPM"), Sink->LastRpm, 50.0f, 0.001f);
	Cycle(false);
	Cycle(false);
	Bridge->TickDevice(Subsystem, Pawn, 0.0f);
	TestEqual(TEXT("Opposite direction and empty frame ignored"), Reel->GetCurrentRevolutionCount(), 1);
	TestEqual(TEXT("No extra speed update"), Sink->BroadcastCount, 1);

	/** @brief 2026-12-26 の UE 実測通知 120～131。往復する辺を含む 2 周期を実時間差で再生する。 */
	constexpr struct { double Offset; uint8 State; } Measured[] = {
		{0.000000, 2}, {0.120144, 3}, {1.020095, 1}, {1.020207, 0},
		{1.559869, 2}, {1.619958, 3}, {1.739981, 2}, {1.740126, 3},
		{1.740653, 2}, {1.799990, 3}, {2.583433, 1}, {2.583619, 0}
	};
	const double Start = Time + 0.1;
	for (const auto& Sample : Measured)
	{
		Time = Start + Sample.Offset;
		Bus->Push(EFishingBleEvent::Notify, 0xD4BD, Sample.State, Time);
		Hub.Tick(Time);
		Bridge->TickDevice(Subsystem, Pawn, 0.0f);
	}
	TestEqual(TEXT("Recorded foot trace adds one turn"), Reel->GetCurrentRevolutionCount(), 2);
	TestEqual(TEXT("One update for the recorded turn"), Sink->BroadcastCount, 2);
	TestEqual(TEXT("Recorded 1.563412 second interval"), Sink->LastRpm, 19.1888f, 0.001f);
	AddInfo(FString::Printf(TEXT("Recorded turn: %.4f RPM"), Sink->LastRpm));
	return true;
}
#endif
