#pragma once

#include "CoreMinimal.h"
#include "Misc/Parse.h"

namespace FishingBle
{
	constexpr uint16 StateId = 0xD4BD;

	/** @brief Windows の旧端末 ID と広告から保存した ID の双方から、末尾ではなく全 48 ビットを取得する。 */
	inline uint64 DeviceAddress(const FString& Id)
	{
		if (Id.Len() < 17 || (Id.Len() > 17 && Id[Id.Len() - 18] != TEXT('-'))) { return 0; }
		uint64 Address = 0;
		for (int32 I = 0; I < 17; ++I)
		{
			const TCHAR C = Id[Id.Len() - 17 + I];
			if (I % 3 == 2)
			{
				if (C != TEXT(':')) { return 0; }
				continue;
			}
			if (!FChar::IsHexDigit(C)) { return 0; }
			Address = (Address << 4) | FParse::HexDigit(C);
		}
		return Address;
	}
}

/** @brief 1 回の探索または接続に限定した非同期イベント。 */
enum class EFishingBleEvent : uint8
{
	Found, ScanDone, Linked, Subscribed, Read, Notify, Failed, Disconnected
};

struct FFishingBleEvent
{
	EFishingBleEvent Kind = EFishingBleEvent::Failed;
	FString DeviceId;
	FString Tail;
	FString Error;
	uint16 Characteristic = 0;
	TArray<uint8> Data;
	double TimeSec = 0.0;
};

/** @brief 接続ごとにキューを分離し、停止後の通知を次の接続へ渡さない。 */
class IFishingBleTransport
{
public:
	virtual ~IFishingBleTransport() = default;
	virtual void Scan() = 0;
	virtual void Connect(const FString& DeviceId) = 0;
	virtual void Stop() = 0;
	virtual bool Poll(FFishingBleEvent& Out) = 0;
};

TUniquePtr<IFishingBleTransport> CreateFishingBleTransport();
