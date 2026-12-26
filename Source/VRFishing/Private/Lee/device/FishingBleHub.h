#pragma once

#include "Lee/device/FishingBleTransport.h"
#include "Lee/device/FishingBleBicycle.h"

/** @brief 永続化する ID と表示用の末尾を区別する。 */
struct FFishingBleIdentity
{
	FString Id;
	FString Tail;

	bool Matches(const FFishingBleIdentity& Other) const
	{
		const uint64 Address = FishingBle::DeviceAddress(Id);
		return !Id.IsEmpty() && (Id.Equals(Other.Id, ESearchCase::IgnoreCase)
			|| (Address != 0 && Address == FishingBle::DeviceAddress(Other.Id)));
	}
};

/** @brief ゲームスレッドでのみ変更する。接続ごとに新しい受信キューを所有する。 */
struct FFishingBleSlot
{
	FFishingBleIdentity Binding;
	TUniquePtr<IFishingBleTransport> Transport;
	uint32 Generation = 0;
	bool bEnabled = false;
	bool bLinked = false;
	bool bSubscribed = false;
	bool bSampleAccepted = false;
	uint64 Packets = 0;
	uint64 Notifications = 0;
	uint64 Payloads = 0;
	uint64 Rejected = 0;
	double LastPacket = -1;
	double RetryAt = 0;
	int32 RetrySeconds = 0;
	double Deadline = 0;
	FString Error;

	bool Ready() const { return bLinked && bSubscribed; }
	const TCHAR* Stage() const;
};

/** @brief PIE 画面デバッグ用の色付き 1 行データ。 */
struct FFishingBleDebugLine
{
	FColor Color = FColor::White;
	FString Text;
};

/** @brief 自転車の再接続、入力の配送、ローカル設定を管理する。 */
class FFishingBleHub
{
public:
	using FFactory = TFunction<TUniquePtr<IFishingBleTransport>()>;
	FFishingBleHub(uint32& InGeneration, bool bBikeEnabled,
		const FString& InPath, FFactory InFactory = CreateFishingBleTransport);
	~FFishingBleHub();
	void Tick(double Now);
	void ResetWorld();
	void Command(const TArray<FString>& Args);
	FString Status() const;
	/** @brief PIE 画面上に確認用デバッグ情報（接続状態・脚部履歴・探索結果）を組み立てる。 */
	TArray<FFishingBleDebugLine> DebugLines(double Now, bool bInvertBike, int32 BikeCyclesPerRev) const;
	EFishingWiredDeviceState State() const;
	FBicycleMotionSnapshotCore Motion(double Now) const;
	FBicycleDrainResult Drain(double Now);
	bool Bind(const FFishingBleIdentity& Device);
private:
	void ResetSlot();
	void Fail(double Now, const FString& Error);
	void Receive(const FFishingBleEvent& Event);
	void PollScan(double Now);
	uint32& Generation;
	FString Path;
	FFactory Factory;
	FFishingBleSlot Slot;
	/** @brief 旧設定の手部 ID は同名機の誤接続防止にのみ使う。 */
	FFishingBleIdentity ReservedDevice;
	FFishingBleBicycle Bike;
	TArray<uint8> RecentBikeStates;
	TUniquePtr<IFishingBleTransport> Scanner;
	TArray<FFishingBleIdentity> Devices;
	double ScanDeadline = 0;
	double CaptureFrom = 0;
	double CaptureUntil = 0;
};
