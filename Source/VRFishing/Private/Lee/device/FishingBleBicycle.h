// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Lee/device/FishingBicycleMotionDecoder.h"
#include "Lee/device/FishingWiredDeviceTypes.h"

/**
 * @brief BLE 自転車（D4BD の 1 バイト状態）を既存デコーダへ渡す純 C++ アダプタ。
 * @note  ゲームスレッド専用。UObject 非依存。BLE の初読競合と接続代次の発行は呼び出し側が担う。
 *        本クラスは渡された D4BD ペイロードだけを検証し、FBicycleMotionDecoder へ Feed する。
 *        方向反転と 1 回転あたり周期数は適用しない（Bridge / Settings 側の既存口径を維持する）。
 */
class FFishingBleBicycle
{
public:
	/** 完走周期イベントキューの容量上限（有線ワーカーと同じ 256。超過時は最古を破棄） */
	static constexpr int32 MaxCycleEventQueueSize = 256;

	/**
	 * @brief 復号状態・イベントキュー・診断計数を初期化し、接続代次を設定する。
	 * @param Generation 呼び出し側が発行した接続代次。以降のスナップショットとイベントへ添付する。
	 * @note  再接続時に半周期・未消費イベント・旧基準を持ち越さない。
	 */
	void Reset(uint32 Generation);

	/**
	 * @brief D4BD ペイロードを検証し、有効ならデコーダへ取り込む。
	 * @param Data 通知または初読の生バイト列。長さ 1 かつ値 0..3 のみ受理する。
	 * @param TimeSec 単調受信時刻 [秒]。非有限、または直前の受理時刻より過去なら拒否する。
	 * @return 受理して Feed した場合 true。不正パケット・時刻逆行は false（状態は変えない）。
	 * @note  同一状態の再送は有効パケットとして計数するが、デコーダは辺を増やさない。
	 */
	bool Feed(const TArray<uint8>& Data, double TimeSec);

	/**
	 * @brief 現在時刻 NowSec での運動スナップショットを返す（内部状態は変えない）。
	 * @note  TimestampSec は最後に受理したパケットの受信時刻を保持する。
	 *        静止が停止タイムアウトを超えた場合、デコーダ口径どおり Phase=Stopped / RPM=0 になる。
	 *        未受信時は bValid=false。
	 */
	FBicycleMotionSnapshotCore Snapshot(double NowSec) const;

	/**
	 * @brief 接続代次・スナップショット・完走周期イベントをまとめて取り出す。
	 * @param NowSec スナップショット計算に使う現在時刻 [秒]
	 * @return 取得後イベントキューは空になる。イベントは受信順。
	 */
	FBicycleDrainResult Drain(double NowSec);

	/** @brief 現在の接続代次 */
	uint32 GetGeneration() const { return ConnectionGeneration; }

	/** @brief キュー満杯で破棄した完走周期イベントの累計 */
	int32 GetDroppedCycleEventCount() const { return DroppedCycleEventCount; }

private:
	/** @brief デコーダから完走周期イベントを取り出し、代次を付けて転送キューへ積む */
	void HarvestCycleEvents();

	/** @brief 転送キューへ 1 件追加する。満杯なら最古を破棄して計数する */
	void EnqueueCycleEvent(const FBicycleCycleEventCore& Event);

	/** 自転車の生状態（0..3）を回転へ復号する既存デコーダ */
	FBicycleMotionDecoder Decoder;

	/** 完走周期イベントの転送キュー（Drain で空になる） */
	TArray<FBicycleCycleEventCore> CycleEventQueue;

	/** 呼び出し側が Reset で設定した接続代次 */
	uint32 ConnectionGeneration = 0;

	/** 有効な状態パケットを 1 件でも受理したか */
	bool bHasSample = false;

	/** 最後に受理したパケットの単調受信時刻 [秒] */
	double LastSampleTimeSec = 0.0;

	/** 状態パケット（1 バイト 0..3）の受理累計 */
	uint32 StateFrameCount = 0;

	/** 不正パケット（長さ不一致・値域外・非有限時刻・時刻逆行）の累計 */
	uint32 OtherFrameCount = 0;

	/** キュー満杯で破棄した完走周期イベントの累計 */
	int32 DroppedCycleEventCount = 0;
};
