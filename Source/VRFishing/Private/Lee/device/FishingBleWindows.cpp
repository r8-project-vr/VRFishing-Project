// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/device/FishingBleTransport.h"
#include "VRFishingLog.h"

#if PLATFORM_WINDOWS

#include "HAL/PlatformTime.h"
#include "Async/Async.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

#include "Windows/AllowWindowsPlatformTypes.h"
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.Advertisement.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Storage.Streams.h>
#include "Windows/HideWindowsPlatformTypes.h"

namespace
{
	namespace WinBle = winrt::Windows::Devices::Bluetooth;
	namespace WinAdv = winrt::Windows::Devices::Bluetooth::Advertisement;
	namespace WinGatt = winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
	namespace WinFound = winrt::Windows::Foundation;
	namespace WinStreams = winrt::Windows::Storage::Streams;

	/** @brief 対象 BLE デバイス名（手部・自転車ともに同一名）。 */
	constexpr const TCHAR* TargetDeviceName = TEXT("BicycleDevice");

	/** @brief カスタム主サービス UUID 末尾 16bit（682a0468-1482-63be-dc47-4296d65ad4b8）。 */
	constexpr uint16 PrimaryServiceShortUuid = 0xD4B8u;

	/** @brief 有界イベントキューの最大件数（末尾 1 枠はオーバーフロー等の終端通知用に確保）。 */
	constexpr size_t MaxEventQueueCapacity = 512;

	/** @brief BLE 広告を収集する時間上限 [秒]。 */
	constexpr double ScanTimeoutSec = 5.0;

	/** @brief デバイスハンドル取得のタイムアウト [秒]。 */
	constexpr double OpenDeviceTimeoutSec = 5.0;

	/** @brief GATT サービス/特徴探索・読取・CCCD 書込のタイムアウト [秒]。 */
	constexpr double GattOpTimeoutSec = 5.0;

	/** @brief 1 回のサービス取得試行のタイムアウト [秒]。 */
	constexpr double ServiceAttemptTimeoutSec = 8.0;

	/** @brief 終了時の CCCD 原設定復元タイムアウト [秒]（切断中デバイスの終了遅延を上限化）。 */
	constexpr double CleanupRestoreTimeoutSec = 1.5;

	/** @brief 購読維持中の接続状態ポーリング待機間隔 [ミリ秒]。 */
	constexpr int64 KeepAlivePollIntervalMs = 250;

	/** @brief 無通信時の軽量 Uncached 保活リード周期 [秒]（42 秒実測成功時の 0.85 秒周期に合わせる）。 */
	constexpr double KeepAliveReadIntervalSec = 0.85;

	/** @brief 軽量保活リードのタイムアウト [秒]。 */
	constexpr double KeepAliveReadTimeoutSec = 2.0;

	/** @brief 保活リードの連続失敗許容回数（超過で切断判定）。 */
	constexpr int32 MaxConsecutiveKeepAliveFailures = 3;

	/** @brief 同一クロック刻みでの単調時刻保証用オフセット [秒]。 */
	constexpr double MonotonicTimeEpsilonSec = 1.0e-6;

	/**
	 * @brief 共通プレフィックスと末尾 16bit からカスタム BLE GUID を組み立てる。
	 * @param InShortTail UUID 末尾 4 桁（例: 0xD4B8, 0xD4BD）。
	 * @return 128bit WinRT GUID。
	 */
	constexpr winrt::guid MakeFishingBleGuid(uint16 InShortTail)
	{
		return winrt::guid{
			0x682a0468u,
			0x1482u,
			0x63beu,
			{
				0xdcu,
				0x47u,
				0x42u,
				0x96u,
				0xd6u,
				0x5au,
				static_cast<uint8_t>((InShortTail >> 8) & 0xFFu),
				static_cast<uint8_t>(InShortTail & 0xFFu)
			}
		};
	}

	/**
	 * @brief 48bit Bluetooth アドレス値から末尾 2 バイト（XX:XX 形式）を整形する。
	 * @param InAddress BluetoothLEDevice::BluetoothAddress() の戻り値。
	 * @return 大文字 XX:XX 文字列（アドレス 0 の場合は空文字）。
	 */
	FString FormatAddressTailFromUInt64(uint64 InAddress)
	{
		if (InAddress == 0)
		{
			return FString();
		}
		const uint32 HighByte = static_cast<uint32>((InAddress >> 8) & 0xFFull);
		const uint32 LowByte = static_cast<uint32>(InAddress & 0xFFull);
		return FString::Printf(TEXT("%02X:%02X"), HighByte, LowByte);
	}

	/**
	 * @brief DeviceAddress 文字列または DeviceId 文字列からアドレス末尾 2 バイト（XX:XX）を抽出する。
	 * @param InText Bluetooth アドレスまたは Windows DeviceId。
	 * @return 大文字 XX:XX 文字列（抽出不能時は空文字）。
	 */
	FString ExtractAddressTailFromText(const FString& InText)
	{
		FString Segment = InText;
		int32 DashIndex = INDEX_NONE;
		if (Segment.FindLastChar(TEXT('-'), DashIndex) && DashIndex + 1 < Segment.Len())
		{
			const FString Candidate = Segment.Mid(DashIndex + 1);
			if (Candidate.Contains(TEXT(":")))
			{
				Segment = Candidate;
			}
		}

		TCHAR HexDigits[4] = {};
		int32 Collected = 0;
		for (int32 Index = Segment.Len() - 1; Index >= 0 && Collected < 4; --Index)
		{
			const TCHAR Ch = Segment[Index];
			if (FChar::IsHexDigit(Ch))
			{
				HexDigits[3 - Collected] = FChar::ToUpper(Ch);
				++Collected;
			}
		}

		if (Collected < 4)
		{
			return FString();
		}

		return FString::Printf(TEXT("%c%c:%c%c"), HexDigits[0], HexDigits[1], HexDigits[2], HexDigits[3]);
	}

	/**
	 * @brief GattCommunicationStatus を診断用文字列へ変換する。
	 * @param InStatus WinRT GATT 通信ステータス。
	 * @return 状態名文字列。
	 */
	const TCHAR* GattStatusToString(WinGatt::GattCommunicationStatus InStatus)
	{
		switch (InStatus)
		{
		case WinGatt::GattCommunicationStatus::Success:       return TEXT("Success");
		case WinGatt::GattCommunicationStatus::Unreachable:   return TEXT("Unreachable");
		case WinGatt::GattCommunicationStatus::ProtocolError: return TEXT("ProtocolError");
		case WinGatt::GattCommunicationStatus::AccessDenied:  return TEXT("AccessDenied");
		default:                                              return TEXT("Unknown");
		}
	}

	/**
	 * @brief winrt::hresult_error を HRESULT 付き文字列へ整形する。
	 * @param InError キャッチした WinRT 例外。
	 * @return 診断用エラー文字列。
	 */
	FString FormatHResultError(const winrt::hresult_error& InError)
	{
		const uint32 HrCode = static_cast<uint32>(static_cast<int32>(InError.code()));
		return FString::Printf(TEXT("WinRT HRESULT 0x%08X"), HrCode);
	}

	/**
	 * @brief WinRT IBuffer の内容をバイト配列へ安全に複製する（0 バイト読取も正常扱い）。
	 * @param InBuffer WinRT バッファ（nullptr 許容）。
	 * @return 複製したバイト配列。
	 */
	TArray<uint8> CopyBufferBytes(WinStreams::IBuffer const& InBuffer)
	{
		TArray<uint8> Result;
		if (!InBuffer)
		{
			return Result;
		}
		const uint32 ByteLength = InBuffer.Length();
		if (ByteLength == 0)
		{
			return Result;
		}
		Result.SetNumUninitialized(static_cast<int32>(ByteLength));
		WinStreams::DataReader Reader = WinStreams::DataReader::FromBuffer(InBuffer);
		Reader.ReadBytes(winrt::array_view<uint8_t>(Result.GetData(), Result.GetData() + ByteLength));
		return Result;
	}

	/**
	 * @brief ワーカースレッド用の MTA COM アパートメント RAII ガード。
	 * @note 全 WinRT オブジェクトを破棄した後にデストラクタが走るよう、最外スコープに配置すること。
	 */
	class FScopedWinRtMta
	{
	public:
		FScopedWinRtMta()
		{
			try
			{
				winrt::init_apartment(winrt::apartment_type::multi_threaded);
				bInitialized = true;
			}
			catch (const winrt::hresult_error& Ex)
			{
				InitError = FormatHResultError(Ex);
			}
			catch (...)
			{
				InitError = TEXT("Failed to initialize WinRT MTA apartment");
			}
		}

		~FScopedWinRtMta()
		{
			if (bInitialized)
			{
				try
				{
					winrt::uninit_apartment();
				}
				catch (...)
				{
				}
			}
		}

		bool IsInitialized() const { return bInitialized; }
		const FString& GetInitError() const { return InitError; }

	private:
		bool bInitialized = false;
		FString InitError;
	};

	/** @brief 非同期待機の結果区分。 */
	enum class EWinRtAwaitResult : uint8
	{
		Completed,
		Cancelled,
		TimedOut,
		Error
	};

	/** @brief 1 回の WinRT IAsyncOperation 完了通知を受け取る共有フラグ。 */
	struct FAsyncCompletionFlag
	{
		std::atomic<bool> bDone{ false };
		std::atomic<int32> Status{ static_cast<int32>(WinFound::AsyncStatus::Started) };
	};

	/**
	 * @brief トランスポート本体と WinRT コールバック間で共有するスレッド安全状態。
	 * @note WinRT コールバックは本構造体への weak_ptr のみを保持し、本体破棄後の遅延発火を無害化する。
	 */
	struct FFishingBleWinSessionShared
	{
		/** @brief 停止要求・非同期待機起床用のミューテックス。 */
		std::mutex WaitMutex;
		/** @brief 停止要求・非同期完了・切断通知でワーカーを即時起床する条件変数。 */
		std::condition_variable WaitCv;

		/** @brief Stop() 要求フラグ（true 後は新規イベント投入・待機継続を抑止）。 */
		std::atomic<bool> bStopRequested{ false };
		/** @brief 終了処理開始フラグ（true 後の遅延コールバックを破棄）。 */
		std::atomic<bool> bTeardownStarted{ false };
		/** @brief サービス発見済み（Linked 送出済み）か。 */
		std::atomic<bool> bLinked{ false };
		/** @brief 最後に通知または保活リードで通信成功した単調時刻 [秒]。 */
		std::atomic<double> LastActivitySec{ 0.0 };
		/** @brief Disconnected 通知を既に送出したか（多重送出防止）。 */
		std::atomic<bool> bDisconnectedNotified{ false };
		/** @brief キュー溢れで Failed を送出済みか。 */
		std::atomic<bool> bOverflowLatched{ false };

		/** @brief イベントキューおよび単調時刻の保護ミューテックス。 */
		std::mutex QueueMutex;
		/** @brief ゲームスレッドへ渡す有界 FIFO キュー。 */
		std::deque<FFishingBleEvent> EventQueue;
		/** @brief 直前に発行したイベント時刻（単調増加保証用）。 */
		double LastEventTimeSec = 0.0;

		/** @brief 接続対象 DeviceId / Tail（切断・溢れ通知でも一貫して添付する）。 */
		FString BoundDeviceId;
		FString BoundTail;

		/**
		 * @brief QueueMutex 保持中に厳密単調増加のタイムスタンプを採番する。
		 * @return 単調増加が保証された秒時刻（FPlatformTime::Seconds() 基準）。
		 */
		double NextMonotonicTimeLocked()
		{
			double NowSec = FPlatformTime::Seconds();
			if (NowSec <= LastEventTimeSec)
			{
				NowSec = LastEventTimeSec + MonotonicTimeEpsilonSec;
			}
			LastEventTimeSec = NowSec;
			return NowSec;
		}

		/**
		 * @brief 通常イベントを有界キューへ積む。満杯時は Failed を 1 回だけ積み終了を促す。
		 * @param InEvent 投入するイベント（TimeSec は内部で単調採番する）。
		 * @return true = 正常投入 / false = 停止中またはキュー溢れで投入不可。
		 */
		bool EnqueueDataEvent(FFishingBleEvent&& InEvent)
		{
			bool bTriggerOverflowWake = false;
			{
				std::lock_guard<std::mutex> Lock(QueueMutex);
				if (bStopRequested.load() || bTeardownStarted.load() || bOverflowLatched.load())
				{
					return false;
				}

				if (EventQueue.size() >= (MaxEventQueueCapacity - 1))
				{
					bOverflowLatched.store(true);
					FFishingBleEvent OverflowEvent;
					OverflowEvent.Kind = EFishingBleEvent::Failed;
					OverflowEvent.DeviceId = !InEvent.DeviceId.IsEmpty() ? InEvent.DeviceId : BoundDeviceId;
					OverflowEvent.Tail = !InEvent.Tail.IsEmpty() ? InEvent.Tail : BoundTail;
					OverflowEvent.Error = FString::Printf(
						TEXT("BLE event queue overflow (capacity=%u)"),
						static_cast<uint32>(MaxEventQueueCapacity));
					OverflowEvent.TimeSec = NextMonotonicTimeLocked();
					EventQueue.push_back(MoveTemp(OverflowEvent));
					bTriggerOverflowWake = true;
				}
				else
				{
					InEvent.TimeSec = NextMonotonicTimeLocked();
					EventQueue.push_back(MoveTemp(InEvent));
					return true;
				}
			}

			if (bTriggerOverflowWake)
			{
				std::lock_guard<std::mutex> WakeLock(WaitMutex);
				WaitCv.notify_all();
			}
			return false;
		}

		/**
		 * @brief 終端イベント（Failed / Disconnected / ScanDone）を予約枠を含めて投入する。
		 * @param InEvent 投入する終端イベント。
		 */
		void EnqueueTerminalEvent(FFishingBleEvent&& InEvent)
		{
			std::lock_guard<std::mutex> Lock(QueueMutex);
			if (bStopRequested.load() || bTeardownStarted.load())
			{
				return;
			}
			if (bOverflowLatched.load() && InEvent.Kind != EFishingBleEvent::ScanDone)
			{
				return;
			}
			if (EventQueue.size() >= MaxEventQueueCapacity)
			{
				EventQueue.pop_front();
			}
			InEvent.TimeSec = NextMonotonicTimeLocked();
			EventQueue.push_back(MoveTemp(InEvent));
		}

		/**
		 * @brief ゲームスレッドから 1 件イベントを取り出す（非ブロッキング）。
		 * @param OutEvent 取り出したイベントの格納先。
		 * @return true = 取得成功 / false = キュー空。
		 */
		bool PollEvent(FFishingBleEvent& OutEvent)
		{
			std::lock_guard<std::mutex> Lock(QueueMutex);
			if (EventQueue.empty())
			{
				return false;
			}
			OutEvent = MoveTemp(EventQueue.front());
			EventQueue.pop_front();
			return true;
		}

		/** @brief Stop() 完了時に残余イベントを破棄する。 */
		void ClearQueue()
		{
			std::lock_guard<std::mutex> Lock(QueueMutex);
			EventQueue.clear();
		}
	};

	/**
	 * @brief WinRT IAsyncOperation をタイムアウトおよび停止要求対応で待機する。
	 * @tparam TResult 非同期操作の戻り値型。
	 * @param InShared 共有状態（WaitMutex/WaitCv/bStopRequested）。
	 * @param InOp 待機対象の WinRT 非同期操作。
	 * @param InTimeoutSec タイムアウト秒。
	 * @param bHonorStopRequest true のとき Stop() 要求で即時キャンセルする。
	 * @param OutResult 完了時の結果格納先。
	 * @param OutError 失敗/タイムアウト時の診断メッセージ格納先。
	 * @return 待機結果区分。
	 */
	template <typename TResult>
	EWinRtAwaitResult AwaitWinRtAsync(
		const std::shared_ptr<FFishingBleWinSessionShared>& InShared,
		WinFound::IAsyncOperation<TResult> const& InOp,
		double InTimeoutSec,
		bool bHonorStopRequest,
		TResult& OutResult,
		FString& OutError)
	{
		if (!InOp)
		{
			OutError = TEXT("Null WinRT async operation");
			return EWinRtAwaitResult::Error;
		}
		if (bHonorStopRequest && InShared->bStopRequested.load())
		{
			try { InOp.Cancel(); } catch (...) {}
			OutError = TEXT("Stopped");
			return EWinRtAwaitResult::Cancelled;
		}

		const std::shared_ptr<FAsyncCompletionFlag> Flag = std::make_shared<FAsyncCompletionFlag>();
		const std::weak_ptr<FFishingBleWinSessionShared> WeakShared = InShared;

		try
		{
			InOp.Completed([WeakShared, Flag](WinFound::IAsyncOperation<TResult> const&, WinFound::AsyncStatus InStatus) noexcept
			{
				if (const std::shared_ptr<FFishingBleWinSessionShared> Locked = WeakShared.lock())
				{
					{
						std::lock_guard<std::mutex> Lock(Locked->WaitMutex);
						Flag->Status.store(static_cast<int32>(InStatus));
						Flag->bDone.store(true);
					}
					Locked->WaitCv.notify_all();
				}
				else
				{
					Flag->Status.store(static_cast<int32>(InStatus));
					Flag->bDone.store(true);
				}
			});
		}
		catch (const winrt::hresult_error& Ex)
		{
			OutError = FormatHResultError(Ex);
			return EWinRtAwaitResult::Error;
		}
		catch (...)
		{
			OutError = TEXT("Failed to attach Completed handler");
			return EWinRtAwaitResult::Error;
		}

		const int64 TimeoutMs = static_cast<int64>(FMath::Max(InTimeoutSec, 0.05) * 1000.0);
		const auto Deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TimeoutMs);
		{
			std::unique_lock<std::mutex> Lock(InShared->WaitMutex);
			InShared->WaitCv.wait_until(Lock, Deadline, [&]()
			{
				return Flag->bDone.load() || (bHonorStopRequest && InShared->bStopRequested.load());
			});
		}

		if (bHonorStopRequest && InShared->bStopRequested.load() && !Flag->bDone.load())
		{
			try { InOp.Cancel(); } catch (...) {}
			OutError = TEXT("Stopped");
			return EWinRtAwaitResult::Cancelled;
		}

		if (!Flag->bDone.load())
		{
			try { InOp.Cancel(); } catch (...) {}
			OutError = FString::Printf(TEXT("Timed out after %.2fs"), InTimeoutSec);
			return EWinRtAwaitResult::TimedOut;
		}

		const WinFound::AsyncStatus FinalStatus = static_cast<WinFound::AsyncStatus>(Flag->Status.load());
		if (FinalStatus == WinFound::AsyncStatus::Completed)
		{
			try
			{
				OutResult = InOp.GetResults();
				return EWinRtAwaitResult::Completed;
			}
			catch (const winrt::hresult_error& Ex)
			{
				OutError = FormatHResultError(Ex);
				return EWinRtAwaitResult::Error;
			}
			catch (...)
			{
				OutError = TEXT("Unexpected exception in GetResults()");
				return EWinRtAwaitResult::Error;
			}
		}

		if (FinalStatus == WinFound::AsyncStatus::Canceled)
		{
			OutError = TEXT("Operation canceled");
			return EWinRtAwaitResult::Cancelled;
		}

		try
		{
			const winrt::hresult ErrCode = InOp.ErrorCode();
			OutError = FString::Printf(TEXT("Async error HRESULT 0x%08X"), static_cast<uint32>(static_cast<int32>(ErrCode)));
		}
		catch (...)
		{
			OutError = TEXT("Async operation failed");
		}
		return EWinRtAwaitResult::Error;
	}

	using FAdvertisedDevices = std::unordered_map<uint64, WinBle::BluetoothAddressType>;

	/** @brief 未ペアリング機も対象とし、指定済みの機器は全アドレスで照合する。 */
	FAdvertisedDevices WatchBicycleDevices(const std::shared_ptr<FFishingBleWinSessionShared>& Shared, uint64 Target)
	{
		const auto Found = std::make_shared<FAdvertisedDevices>();
		const std::weak_ptr<FFishingBleWinSessionShared> Weak = Shared;
		WinAdv::BluetoothLEAdvertisementWatcher Watcher;
		Watcher.ScanningMode(WinAdv::BluetoothLEScanningMode::Active);
		const auto Token = Watcher.Received([Weak, Found, Target](auto const&, const WinAdv::BluetoothLEAdvertisementReceivedEventArgs& Args) noexcept
		{
			const auto Session = Weak.lock();
			if (!Session || Session->bStopRequested.load()) { return; }
			try
			{
				const uint64 Address = Args.BluetoothAddress();
				if (!Address || (Target && Address != Target)) { return; }
				const auto Advertisement = Args.Advertisement();
				bool bMatch = Advertisement.LocalName() == TargetDeviceName;
				for (const auto& Uuid : Advertisement.ServiceUuids())
				{
					if (Uuid == MakeFishingBleGuid(PrimaryServiceShortUuid)) { bMatch = true; break; }
				}
				if (!bMatch) { return; }
				const auto Type = Args.BluetoothAddressType();
				std::lock_guard<std::mutex> Lock(Session->WaitMutex);
				if (Found->emplace(Address, Type).second && Target) { Session->WaitCv.notify_all(); }
			}
			catch (...) {}
		});
		Watcher.Start();
		FAdvertisedDevices Result;
		{
			std::unique_lock<std::mutex> Lock(Shared->WaitMutex);
			Shared->WaitCv.wait_for(Lock, std::chrono::milliseconds(static_cast<int64>(ScanTimeoutSec * 1000)),
				[&]() { return Shared->bStopRequested.load() || (Target && !Found->empty()); });
			Result = *Found;
		}
		Watcher.Received(Token);
		Watcher.Stop();
		return Result;
	}

	using FCccdMode = WinGatt::GattClientCharacteristicConfigurationDescriptorValue;

	/** @brief WinRT の標準取得が ProtocolError を返す未ペアリング機では 2902 を直接読む。 */
	bool ReadCccd(const std::shared_ptr<FFishingBleWinSessionShared>& Shared,
		const WinGatt::GattCharacteristic& Characteristic, bool bStopping, FCccdMode& Mode, FString& Error)
	{
		const double Timeout = bStopping ? CleanupRestoreTimeoutSec : GattOpTimeoutSec;
		WinGatt::GattReadClientCharacteristicConfigurationDescriptorResult Standard{ nullptr };
		if (AwaitWinRtAsync(Shared, Characteristic.ReadClientCharacteristicConfigurationDescriptorAsync(),
			Timeout, !bStopping, Standard, Error) != EWinRtAwaitResult::Completed || !Standard) { return false; }
		if (Standard.Status() == WinGatt::GattCommunicationStatus::Success)
		{
			Mode = Standard.ClientCharacteristicConfigurationDescriptor();
			return true;
		}
		constexpr winrt::guid CccdId{0x2902u, 0u, 0x1000u, {0x80,0,0,0x80,0x5f,0x9b,0x34,0xfb}};
		WinGatt::GattDescriptorsResult Descriptors{ nullptr };
		if (AwaitWinRtAsync(Shared, Characteristic.GetDescriptorsForUuidAsync(CccdId, WinBle::BluetoothCacheMode::Uncached),
			Timeout, !bStopping, Descriptors, Error) != EWinRtAwaitResult::Completed || !Descriptors ||
			Descriptors.Status() != WinGatt::GattCommunicationStatus::Success || Descriptors.Descriptors().Size() != 1)
		{
			return false;
		}
		WinGatt::GattReadResult Value{ nullptr };
		if (AwaitWinRtAsync(Shared, Descriptors.Descriptors().GetAt(0).ReadValueAsync(WinBle::BluetoothCacheMode::Uncached),
			Timeout, !bStopping, Value, Error) != EWinRtAwaitResult::Completed || !Value ||
			Value.Status() != WinGatt::GattCommunicationStatus::Success) { return false; }
		const auto Bytes = CopyBufferBytes(Value.Value());
		if (Bytes.Num() != 2 || Bytes[1] != 0 || Bytes[0] > 2) { return false; }
		Mode = static_cast<FCccdMode>(Bytes[0]);
		UE_LOG(LogFishing, Log, TEXT("[BLE] Read CCCD 2902 directly: %u"), static_cast<uint32>(Bytes[0]));
		return true;
	}

	/** @brief 購読済み特徴のハンドル・イベントトークン・原 CCCD 設定の記録。 */
	struct FSubscribedCharacteristicRecord
	{
		WinGatt::GattCharacteristic Characteristic{ nullptr };
		winrt::event_token ValueChangedToken{};
		bool bHandlerRegistered = false;
		WinGatt::GattClientCharacteristicConfigurationDescriptorValue OriginalCccd =
			WinGatt::GattClientCharacteristicConfigurationDescriptorValue::None;
		bool bCccdModified = false;
	};

	/**
	 * @brief Windows ネイティブ C++/WinRT BLE トランスポート実装（1 インスタンス = 1 回の探索または接続）。
	 * @note すべての WinRT 呼び出しを専用 MTA バックグラウンドスレッドで串行実行し、
	 *       ゲームスレッドをブロックせず、UObject にも一切触れない。
	 */
	class FFishingBleWindowsTransport final : public IFishingBleTransport
	{
	public:
		FFishingBleWindowsTransport()
			: Shared(std::make_shared<FFishingBleWinSessionShared>())
		{
		}

		virtual ~FFishingBleWindowsTransport() override
		{
			Stop();
		}

		virtual void Scan() override
		{
			if (Shared->bStopRequested.load())
			{
				return;
			}
			bool Expected = false;
			if (!bStarted.compare_exchange_strong(Expected, true))
			{
				UE_LOG(LogFishing, Warning, TEXT("[BLE][Win] Scan ignored: transport instance already started"));
				return;
			}

			std::shared_ptr<FFishingBleWinSessionShared> LocalShared = Shared;
			WorkerThread = std::thread([LocalShared]()
			{
				RunScanWorker(LocalShared);
			});
		}

		virtual void Connect(const FString& InDeviceId) override
		{
			if (Shared->bStopRequested.load())
			{
				return;
			}
			bool Expected = false;
			if (!bStarted.compare_exchange_strong(Expected, true))
			{
				UE_LOG(LogFishing, Warning, TEXT("[BLE][Win] Connect ignored: transport instance already started"));
				return;
			}

			/** @brief 旧セッションの復元完了まで同じ機器への再入を拒否する（DLL 終了時のアロケータ依存を避けるため STL を使用）。 */
			check(IsInGameThread());
			static std::unordered_map<std::wstring, std::weak_ptr<FFishingBleWinSessionShared>> Owners;
			for (auto It = Owners.begin(); It != Owners.end(); )
			{
				if (It->second.expired()) { It = Owners.erase(It); }
				else { ++It; }
			}
			const uint64 Address = FishingBle::DeviceAddress(InDeviceId);
			const FString KeyText = Address ? FString::Printf(TEXT("%012llX"), Address) : InDeviceId.ToLower();
			const std::wstring Key(*KeyText);
			if (Owners.find(Key) != Owners.end())
			{
				EmitFailed(Shared, InDeviceId, FString(), TEXT("Device busy or closing"));
				return;
			}
			Owners.emplace(Key, std::weak_ptr<FFishingBleWinSessionShared>(Shared));
			Shared->BoundDeviceId = InDeviceId;
			Shared->BoundTail = ExtractAddressTailFromText(InDeviceId);

			std::shared_ptr<FFishingBleWinSessionShared> LocalShared = Shared;
			const FString DeviceIdCopy = InDeviceId;
			WorkerThread = std::thread([LocalShared, DeviceIdCopy]()
			{
				RunConnectWorker(LocalShared, DeviceIdCopy);
			});
		}

		virtual void Stop() override
		{
			{
				std::lock_guard<std::mutex> Lock(Shared->WaitMutex);
				Shared->bStopRequested.store(true);
				Shared->bTeardownStarted.store(true);
			}
			Shared->WaitCv.notify_all();

			if (WorkerThread.joinable())
			{
				/** @brief 通常の停止はプールで回収し、終了時だけ DLL 解放前に完了を保証する。 */
				if (GThreadPool && !IsEngineExitRequested())
				{
					Async(EAsyncExecution::ThreadPool, [Worker = std::move(WorkerThread)]() mutable
					{
						Worker.join();
					});
				}
				else { WorkerThread.join(); }
			}

			Shared->ClearQueue();
		}

		virtual bool Poll(FFishingBleEvent& OutEvent) override
		{
			return Shared->PollEvent(OutEvent);
		}

	private:
		/**
		 * @brief 広告から未ペアリング機を含む対象を列挙する。
		 * @param InShared スレッド間共有状態。
		 */
		static void RunScanWorker(const std::shared_ptr<FFishingBleWinSessionShared>& InShared)
		{
			FScopedWinRtMta MtaGuard;
			if (!MtaGuard.IsInitialized())
			{
				EmitFailed(InShared, FString(), FString(), MtaGuard.GetInitError());
				return;
			}

			try
			{
				const auto Devices = WatchBicycleDevices(InShared, 0);
				for (const auto& Entry : Devices)
				{
					const uint64 Address = Entry.first;
					FFishingBleEvent FoundEvent;
					FoundEvent.Kind = EFishingBleEvent::Found;
					FoundEvent.DeviceId = FString::Printf(TEXT("%02X:%02X:%02X:%02X:%02X:%02X"),
						uint32(Address >> 40), uint32(Address >> 32) & 255u, uint32(Address >> 24) & 255u,
						uint32(Address >> 16) & 255u, uint32(Address >> 8) & 255u, uint32(Address) & 255u);
					FoundEvent.Tail = FormatAddressTailFromUInt64(Address);
					if (!InShared->EnqueueDataEvent(MoveTemp(FoundEvent))) { return; }
				}

				FFishingBleEvent DoneEvent;
				DoneEvent.Kind = EFishingBleEvent::ScanDone;
				InShared->EnqueueTerminalEvent(MoveTemp(DoneEvent));
			}
			catch (const winrt::hresult_error& Ex)
			{
				EmitFailed(InShared, FString(), FString(), FormatHResultError(Ex));
			}
			catch (...)
			{
				EmitFailed(InShared, FString(), FString(), TEXT("Unexpected exception during BLE scan"));
			}
		}

		/**
		 * @brief 指定 DeviceId へ接続・GATT 発見・初読・通知購読・維持・終了復元を行うバックグラウンド処理。
		 * @param InShared スレッド間共有状態。
		 * @param InDeviceId 接続対象の Windows BLE DeviceId。
		 */
		static void RunConnectWorker(
			const std::shared_ptr<FFishingBleWinSessionShared>& InShared,
			const FString& InDeviceId)
		{
			FScopedWinRtMta MtaGuard;
			if (!MtaGuard.IsInitialized())
			{
				EmitFailed(InShared, InDeviceId, InShared->BoundTail, MtaGuard.GetInitError());
				return;
			}

			if (InDeviceId.IsEmpty())
			{
				EmitFailed(InShared, InDeviceId, FString(), TEXT("Empty BLE DeviceId"));
				return;
			}

			// 全 WinRT オブジェクトは MtaGuard より内側のスコープで確実に破棄する
			{
				WinBle::BluetoothLEDevice Device{ nullptr };
				WinGatt::GattDeviceService PrimaryService{ nullptr };
				winrt::event_token ConnectionStatusToken{};
				bool bConnectionHandlerRegistered = false;
				FSubscribedCharacteristicRecord Record;
				WinGatt::GattCharacteristic KeepAliveCharacteristic{ nullptr };
				FString DeviceTail = ExtractAddressTailFromText(InDeviceId);
				const uint64 TargetBluetoothAddress = FishingBle::DeviceAddress(InDeviceId);

				auto CleanupSession = [&]()
				{
					InShared->bTeardownStarted.store(true);
					KeepAliveCharacteristic = nullptr;

					// 1. まず全イベントハンドラを解除して後続コールバックを遮断する
					if (Record.bHandlerRegistered && Record.Characteristic)
					{
						try
						{
							Record.Characteristic.ValueChanged(Record.ValueChangedToken);
						}
						catch (...)
						{
						}
						Record.bHandlerRegistered = false;
					}

					if (bConnectionHandlerRegistered && Device)
					{
						try
						{
							Device.ConnectionStatusChanged(ConnectionStatusToken);
						}
						catch (...)
						{
						}
						bConnectionHandlerRegistered = false;
					}

					// 2. 接続が生きている間のみ、変更した CCCD を元の設定へ短時間上限付きで復元する
					bool bCanAttemptRestore = false;
					if (Device && !InShared->bDisconnectedNotified.load())
					{
						try
						{
							bCanAttemptRestore = (Device.ConnectionStatus() == WinBle::BluetoothConnectionStatus::Connected);
						}
						catch (...)
						{
							bCanAttemptRestore = false;
						}
					}

					if (bCanAttemptRestore && Record.bCccdModified && Record.Characteristic)
					{
						try
						{
							WinGatt::GattCommunicationStatus Status = WinGatt::GattCommunicationStatus::Unreachable;
							FString RestoreError;
							FCccdMode Actual{};
							if (AwaitWinRtAsync(InShared,
								Record.Characteristic.WriteClientCharacteristicConfigurationDescriptorAsync(Record.OriginalCccd),
								CleanupRestoreTimeoutSec, false, Status, RestoreError) == EWinRtAwaitResult::Completed &&
								Status == WinGatt::GattCommunicationStatus::Success &&
								ReadCccd(InShared, Record.Characteristic, true, Actual, RestoreError) &&
								Actual == Record.OriginalCccd)
							{
								UE_LOG(LogFishing, Log, TEXT("[BLE] CCCD restored D4BD"));
							}
							else { UE_LOG(LogFishing, Warning, TEXT("[BLE] CCCD restore unconfirmed D4BD")); }
						}
						catch (...) { UE_LOG(LogFishing, Warning, TEXT("[BLE] CCCD restore exception D4BD")); }
					}
					// 3. WinRT GATT/Device ハンドルを逆順で明示的に Close し、OS のセッション残留を防ぐ
					Record.Characteristic = nullptr;

					if (PrimaryService)
					{
						try { PrimaryService.Close(); } catch (...) {}
						PrimaryService = nullptr;
					}
					if (Device)
					{
						try { Device.Close(); } catch (...) {}
						Device = nullptr;
					}
				};

				try
				{
					FString ErrorText;
					if (!TargetBluetoothAddress)
					{
						EmitFailed(InShared, InDeviceId, DeviceTail, TEXT("Invalid binding. Scan and bind again."));
						return;
					}
					const auto Devices = WatchBicycleDevices(InShared, TargetBluetoothAddress);
					if (InShared->bStopRequested.load()) { return; }
					const auto Hit = Devices.find(TargetBluetoothAddress);
					const auto Open = Hit != Devices.end()
						? WinBle::BluetoothLEDevice::FromBluetoothAddressAsync(TargetBluetoothAddress, Hit->second)
						: WinBle::BluetoothLEDevice::FromBluetoothAddressAsync(TargetBluetoothAddress);
					if (AwaitWinRtAsync(InShared, Open, OpenDeviceTimeoutSec, true, Device, ErrorText)
						!= EWinRtAwaitResult::Completed || !Device || Device.BluetoothAddress() != TargetBluetoothAddress)
					{
						EmitFailed(InShared, InDeviceId, DeviceTail, FString::Printf(TEXT("Address open failed: %s"), *ErrorText));
						CleanupSession();
						return;
					}
					UE_LOG(LogFishing, Log, TEXT("[BLE] %s opened via %s"), *DeviceTail,
						Hit != Devices.end() ? TEXT("advertisement") : TEXT("known address"));

					// --- Step 2: 切断監視ハンドラ登録（weak_ptr のみ捕捉） ---
					{
						const std::weak_ptr<FFishingBleWinSessionShared> WeakShared = InShared;
						const FString CapturedId = InDeviceId;
						const FString CapturedTail = DeviceTail;
						ConnectionStatusToken = Device.ConnectionStatusChanged(
							[WeakShared, CapturedId, CapturedTail](WinBle::BluetoothLEDevice const& Sender, WinFound::IInspectable const&) noexcept
							{
								const std::shared_ptr<FFishingBleWinSessionShared> Locked = WeakShared.lock();
								if (!Locked || Locked->bStopRequested.load() || Locked->bTeardownStarted.load())
								{
									return;
								}

								WinBle::BluetoothConnectionStatus CurrentStatus = WinBle::BluetoothConnectionStatus::Disconnected;
								try
								{
									CurrentStatus = Sender.ConnectionStatus();
								}
								catch (...)
								{
									CurrentStatus = WinBle::BluetoothConnectionStatus::Disconnected;
								}

								if (CurrentStatus == WinBle::BluetoothConnectionStatus::Disconnected && Locked->bLinked.load())
								{
									bool Expected = false;
									if (Locked->bDisconnectedNotified.compare_exchange_strong(Expected, true))
									{
										FFishingBleEvent DiscEvent;
										DiscEvent.Kind = EFishingBleEvent::Disconnected;
										DiscEvent.DeviceId = CapturedId;
										DiscEvent.Tail = CapturedTail;
										Locked->EnqueueTerminalEvent(MoveTemp(DiscEvent));

										std::lock_guard<std::mutex> WakeLock(Locked->WaitMutex);
										Locked->WaitCv.notify_all();
									}
								}
							});
						bConnectionHandlerRegistered = true;
					}

					/** @brief 独立リーダーと同様に全サービスをキャッシュなしで取得し、D4B8 のみ保持する。 */
					{
						WinGatt::GattDeviceServicesResult Services{ nullptr };
						if (AwaitWinRtAsync(InShared, Device.GetGattServicesAsync(WinBle::BluetoothCacheMode::Uncached),
							ServiceAttemptTimeoutSec, true, Services, ErrorText) == EWinRtAwaitResult::Completed && Services)
						{
							if (Services.Status() == WinGatt::GattCommunicationStatus::Success)
							{
								for (const auto& Service : Services.Services())
								{
									if (!PrimaryService && Service.Uuid() == MakeFishingBleGuid(PrimaryServiceShortUuid))
									{
										PrimaryService = Service;
									}
									else { Service.Close(); }
								}
							}
							else { ErrorText = GattStatusToString(Services.Status()); }
						}
						if (!PrimaryService || InShared->bStopRequested.load())
						{
							EmitFailed(InShared, InDeviceId, DeviceTail,
								FString::Printf(TEXT("D4B8 discovery failed: %s"), *ErrorText));
							CleanupSession();
							return;
						}
					}

					// リンク確立通知
					InShared->bLinked.store(true);
					{
						FFishingBleEvent LinkedEvent;
						LinkedEvent.Kind = EFishingBleEvent::Linked;
						LinkedEvent.DeviceId = InDeviceId;
						LinkedEvent.Tail = DeviceTail;
						if (!InShared->EnqueueDataEvent(MoveTemp(LinkedEvent)))
						{
							CleanupSession();
							return;
						}
					}

					// --- Step 4: サービス配下の全特徴を Uncached で一括取得 ---
					WinGatt::GattCharacteristicsResult CharsResult{ nullptr };
					{
						const EWinRtAwaitResult CharsRes = AwaitWinRtAsync(
							InShared,
							PrimaryService.GetCharacteristicsAsync(WinBle::BluetoothCacheMode::Uncached),
							GattOpTimeoutSec,
							true,
							CharsResult,
							ErrorText);

						if (CharsRes == EWinRtAwaitResult::Cancelled || InShared->bStopRequested.load())
						{
							CleanupSession();
							return;
						}
						if (CharsRes != EWinRtAwaitResult::Completed || !CharsResult ||
							CharsResult.Status() != WinGatt::GattCommunicationStatus::Success)
						{
							const TCHAR* StatusStr = CharsResult ? GattStatusToString(CharsResult.Status()) : TEXT("None");
							EmitFailed(InShared, InDeviceId, DeviceTail,
								FString::Printf(TEXT("GetCharacteristicsAsync failed (status=%s): %s"), StatusStr, *ErrorText));
							CleanupSession();
							return;
						}
					}

					const auto AllCharacteristics = CharsResult.Characteristics();
					auto FindCharacteristicByShortUuid = [&](uint16 InShortUuid) -> WinGatt::GattCharacteristic
					{
						const winrt::guid TargetGuid = MakeFishingBleGuid(InShortUuid);
						if (AllCharacteristics)
						{
							const uint32 CharCount = AllCharacteristics.Size();
							for (uint32 Index = 0; Index < CharCount; ++Index)
							{
								const WinGatt::GattCharacteristic Candidate = AllCharacteristics.GetAt(Index);
								if (Candidate.Uuid() == TargetGuid)
								{
									return Candidate;
								}
							}
						}
						return WinGatt::GattCharacteristic{ nullptr };
					};

					/** @brief 自転車の状態通知だけを購読し、書き込み専用の特徴には触れない。 */
					constexpr uint16 ShortUuid = FishingBle::StateId;
					{
						if (InShared->bStopRequested.load() || InShared->bDisconnectedNotified.load() || InShared->bOverflowLatched.load())
						{
							CleanupSession();
							return;
						}

						WinGatt::GattCharacteristic TargetChar = FindCharacteristicByShortUuid(ShortUuid);
						if (!TargetChar)
						{
							EmitFailed(InShared, InDeviceId, DeviceTail,
								FString::Printf(TEXT("Characteristic 0x%04X not found"), ShortUuid));
							CleanupSession();
							return;
						}

						const uint32 PropsBits = static_cast<uint32>(TargetChar.CharacteristicProperties());
						const bool bCanRead = (PropsBits & static_cast<uint32>(WinGatt::GattCharacteristicProperties::Read)) != 0;
						const bool bCanNotify = (PropsBits & static_cast<uint32>(WinGatt::GattCharacteristicProperties::Notify)) != 0;
						const bool bCanIndicate = (PropsBits & static_cast<uint32>(WinGatt::GattCharacteristicProperties::Indicate)) != 0;

						if (!bCanNotify && !bCanIndicate)
						{
							EmitFailed(InShared, InDeviceId, DeviceTail,
								FString::Printf(TEXT("Characteristic 0x%04X does not support Notify/Indicate"), ShortUuid));
							CleanupSession();
							return;
						}

						Record.Characteristic = TargetChar;
						Record.OriginalCccd = WinGatt::GattClientCharacteristicConfigurationDescriptorValue::None;

						if (!ReadCccd(InShared, TargetChar, false, Record.OriginalCccd, ErrorText))
						{
							EmitFailed(InShared, InDeviceId, DeviceTail,
								FString::Printf(TEXT("Cannot read original CCCD %04X: %s"), ShortUuid, *ErrorText));
							CleanupSession();
							return;
						}

						// 5c. CCCD 書込直前に ValueChanged ハンドラを登録し初回通知を取りこぼさない
						{
							const std::weak_ptr<FFishingBleWinSessionShared> WeakShared = InShared;
							const FString CapturedId = InDeviceId;
							const FString CapturedTail = DeviceTail;
							Record.ValueChangedToken = TargetChar.ValueChanged(
								[WeakShared, CapturedId, CapturedTail](
									WinGatt::GattCharacteristic const&,
									WinGatt::GattValueChangedEventArgs const& Args) noexcept
								{
									const std::shared_ptr<FFishingBleWinSessionShared> Locked = WeakShared.lock();
									if (!Locked || Locked->bStopRequested.load() || Locked->bTeardownStarted.load())
									{
										return;
									}

									TArray<uint8> Payload;
									try
									{
										Payload = CopyBufferBytes(Args.CharacteristicValue());
									}
									catch (...)
									{
										return;
									}

									FFishingBleEvent NotifyEvent;
									NotifyEvent.Kind = EFishingBleEvent::Notify;
									NotifyEvent.DeviceId = CapturedId;
									NotifyEvent.Tail = CapturedTail;
									NotifyEvent.Characteristic = FishingBle::StateId;
									NotifyEvent.Data = MoveTemp(Payload);
									Locked->LastActivitySec.store(FPlatformTime::Seconds());
									Locked->EnqueueDataEvent(MoveTemp(NotifyEvent));
								});
							Record.bHandlerRegistered = true;
						}

						if (bCanRead)
						{
							KeepAliveCharacteristic = Record.Characteristic;
						}

						// 5d. CCCD を Notify（非対応時のみ Indicate）へ書込み購読開始
						const WinGatt::GattClientCharacteristicConfigurationDescriptorValue DesiredCccd = bCanNotify
							? WinGatt::GattClientCharacteristicConfigurationDescriptorValue::Notify
							: WinGatt::GattClientCharacteristicConfigurationDescriptorValue::Indicate;

						if (Record.OriginalCccd != DesiredCccd)
						{
							WinGatt::GattCommunicationStatus WriteStatus = WinGatt::GattCommunicationStatus::Unreachable;
							Record.bCccdModified = true;
							const EWinRtAwaitResult WriteRes = AwaitWinRtAsync(
								InShared,
								Record.Characteristic.WriteClientCharacteristicConfigurationDescriptorAsync(DesiredCccd),
								GattOpTimeoutSec,
								true,
								WriteStatus,
								ErrorText);

							if (WriteRes == EWinRtAwaitResult::Cancelled || InShared->bStopRequested.load())
							{
								CleanupSession();
								return;
							}
							if (WriteRes != EWinRtAwaitResult::Completed || WriteStatus != WinGatt::GattCommunicationStatus::Success)
							{
								EmitFailed(InShared, InDeviceId, DeviceTail,
									FString::Printf(TEXT("Subscribe CCCD 0x%04X failed (status=%s): %s"),
										ShortUuid, GattStatusToString(WriteStatus), *ErrorText));
								CleanupSession();
								return;
							}
							FCccdMode Actual{};
							if (!ReadCccd(InShared, TargetChar, false, Actual, ErrorText) || Actual != DesiredCccd)
							{
								EmitFailed(InShared, InDeviceId, DeviceTail, TEXT("Notification verification failed"));
								CleanupSession();
								return;
							}
						}
						UE_LOG(LogFishing, Log, TEXT("[BLE] %s subscribed %04X verified"), *DeviceTail, ShortUuid);

						// 特徴ごとの購読完了イベントを 1 回送出
						FFishingBleEvent SubEvent;
						SubEvent.Kind = EFishingBleEvent::Subscribed;
						SubEvent.DeviceId = InDeviceId;
						SubEvent.Tail = DeviceTail;
						SubEvent.Characteristic = ShortUuid;
						if (!InShared->EnqueueDataEvent(MoveTemp(SubEvent)))
						{
							CleanupSession();
							return;
						}

						/** @brief 購読後に初読し、先着通知は上位キューで優先する。 */
						if (bCanRead)
						{
							WinGatt::GattReadResult ReadResult{ nullptr };
							const EWinRtAwaitResult ReadRes = AwaitWinRtAsync(
								InShared,
								TargetChar.ReadValueAsync(WinBle::BluetoothCacheMode::Uncached),
								GattOpTimeoutSec,
								true,
								ReadResult,
								ErrorText);

							if (ReadRes == EWinRtAwaitResult::Cancelled || InShared->bStopRequested.load())
							{
								CleanupSession();
								return;
							}
							if (ReadRes != EWinRtAwaitResult::Completed || !ReadResult ||
								ReadResult.Status() != WinGatt::GattCommunicationStatus::Success)
							{
								const TCHAR* StatusStr = ReadResult ? GattStatusToString(ReadResult.Status()) : TEXT("None");
								EmitFailed(InShared, InDeviceId, DeviceTail,
									FString::Printf(TEXT("Initial ReadValueAsync 0x%04X failed (status=%s): %s"),
										ShortUuid, StatusStr, *ErrorText));
								CleanupSession();
								return;
							}

							FFishingBleEvent ReadEvent;
							ReadEvent.Kind = EFishingBleEvent::Read;
							ReadEvent.DeviceId = InDeviceId;
							ReadEvent.Tail = DeviceTail;
							ReadEvent.Characteristic = ShortUuid;
							ReadEvent.Data = CopyBufferBytes(ReadResult.Value());
							if (!InShared->EnqueueDataEvent(MoveTemp(ReadEvent)))
							{
								CleanupSession();
								return;
							}
						}
					}

					// --- Step 6: 購読維持ループ（軽量 Uncached 保活リードで省電切断を抑止し、通知は捏造しない） ---
					InShared->LastActivitySec.store(FPlatformTime::Seconds());
					int32 ConsecutiveKeepAliveFailures = 0;

					while (!InShared->bStopRequested.load() &&
						!InShared->bDisconnectedNotified.load() &&
						!InShared->bOverflowLatched.load())
					{
						{
							std::unique_lock<std::mutex> Lock(InShared->WaitMutex);
							InShared->WaitCv.wait_for(
								Lock,
								std::chrono::milliseconds(KeepAlivePollIntervalMs),
								[&]()
								{
									return InShared->bStopRequested.load() ||
										InShared->bDisconnectedNotified.load() ||
										InShared->bOverflowLatched.load();
								});
						}

						if (InShared->bStopRequested.load() ||
							InShared->bDisconnectedNotified.load() ||
							InShared->bOverflowLatched.load())
						{
							break;
						}

						// 無通信が一定時間続いたら 0xD4BD を Uncached リードして RF リンクを能動維持する（上位へ偽イベントは送らない）
						const double NowSec = FPlatformTime::Seconds();
						if (KeepAliveCharacteristic && (NowSec - InShared->LastActivitySec.load()) >= KeepAliveReadIntervalSec)
						{
							WinGatt::GattReadResult KeepAliveResult{ nullptr };
							FString KeepAliveErr;
							const EWinRtAwaitResult KeepAliveRes = AwaitWinRtAsync(
								InShared,
								KeepAliveCharacteristic.ReadValueAsync(WinBle::BluetoothCacheMode::Uncached),
								KeepAliveReadTimeoutSec,
								true,
								KeepAliveResult,
								KeepAliveErr);

							if (KeepAliveRes == EWinRtAwaitResult::Cancelled || InShared->bStopRequested.load())
							{
								break;
							}
							if (KeepAliveRes == EWinRtAwaitResult::Completed && KeepAliveResult &&
								KeepAliveResult.Status() == WinGatt::GattCommunicationStatus::Success)
							{
								ConsecutiveKeepAliveFailures = 0;
								InShared->LastActivitySec.store(FPlatformTime::Seconds());
							}
							else
							{
								++ConsecutiveKeepAliveFailures;
								InShared->LastActivitySec.store(FPlatformTime::Seconds());
							}
						}

						// ConnectionStatusChanged 取りこぼし対策の受動チェック + 保活リード連続失敗による実切断判定
						bool bStillConnected = false;
						try
						{
							bStillConnected = (Device.ConnectionStatus() == WinBle::BluetoothConnectionStatus::Connected);
						}
						catch (...)
						{
							bStillConnected = false;
						}

						if (!bStillConnected || ConsecutiveKeepAliveFailures >= MaxConsecutiveKeepAliveFailures)
						{
							bool Expected = false;
							if (InShared->bDisconnectedNotified.compare_exchange_strong(Expected, true))
							{
								FFishingBleEvent DiscEvent;
								DiscEvent.Kind = EFishingBleEvent::Disconnected;
								DiscEvent.DeviceId = InDeviceId;
								DiscEvent.Tail = DeviceTail;
								InShared->EnqueueTerminalEvent(MoveTemp(DiscEvent));
							}
							break;
						}
					}
				}
				catch (const winrt::hresult_error& Ex)
				{
					EmitFailed(InShared, InDeviceId, DeviceTail, FormatHResultError(Ex));
				}
				catch (...)
				{
					EmitFailed(InShared, InDeviceId, DeviceTail, TEXT("Unexpected exception in BLE connect worker"));
				}

				CleanupSession();
			}
		}

		/**
		 * @brief Failed イベントを安全に投入するヘルパー。
		 * @param InShared 共有状態。
		 * @param InDeviceId 対象 DeviceId。
		 * @param InTail アドレス末尾。
		 * @param InError エラー内容。
		 */
		static void EmitFailed(
			const std::shared_ptr<FFishingBleWinSessionShared>& InShared,
			const FString& InDeviceId,
			const FString& InTail,
			const FString& InError)
		{
			if (!InShared || InShared->bStopRequested.load())
			{
				return;
			}
			FFishingBleEvent FailEvent;
			FailEvent.Kind = EFishingBleEvent::Failed;
			FailEvent.DeviceId = InDeviceId;
			FailEvent.Tail = InTail;
			FailEvent.Error = InError;
			InShared->EnqueueTerminalEvent(MoveTemp(FailEvent));
		}

		/** @brief スレッド間共有状態（コールバックと生存を分離）。 */
		std::shared_ptr<FFishingBleWinSessionShared> Shared;
		/** @brief 単発起動ガード（Scan / Connect はインスタンスごとに 1 回のみ）。 */
		std::atomic<bool> bStarted{ false };
		/** @brief WinRT MTA バックグラウンドワーカースレッド。 */
		std::thread WorkerThread;
	};
}

/**
 * @brief Windows ネイティブ C++/WinRT BLE トランスポートインスタンスを生成する。
 * @return IFishingBleTransport 実装の所有ポインタ。
 */
TUniquePtr<IFishingBleTransport> CreateFishingBleTransport()
{
	return MakeUnique<FFishingBleWindowsTransport>();
}

#endif // PLATFORM_WINDOWS
