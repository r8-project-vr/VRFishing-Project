// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Lee/device/FishingWiredDeviceTypes.h"
#include "FishingWiredDeviceSettings.generated.h"

/**
 * @brief 有線デバイス（ASerial/UART）連携の調整項目を Project Settings で設定するための DeveloperSettings。
 * @note 変更は DefaultGame.ini に保存され、再コンパイル不要。実行中の読み取りは都度 CDO を参照するため即時反映される。
 * @note 「Fishing Wired Device (有線デバイス設定)」カテゴリで表示される。
 *       2 台（アームトラッカー 0x02 / 自転車 0x03）は種別ごとのスイッチと COM 指定で同時接続できる。
 *       デバイス実機が未完成の間は bUseSimulator=true（既定）で模擬データが流れる（両デバイス分を生成）。
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Fishing Wired Device (有線デバイス設定)"))
class VRFISHING_API UFishingWiredDeviceSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// ==================== 接続 ====================

	/** @brief GameInstance 起動時に自動で接続処理を開始するか（Win64 のみ動作。模擬モード時は模擬データ生成を開始） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "接続")
	bool bAutoConnectOnStartup = true;

	/** @brief アームトラッカー(0x02)に接続するか。実機が手元に無い間は false で探査を止められる */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "接続")
	bool bConnectArmTracker = true;

	/** @brief 自転車デバイス(0x03)に接続するか。実機が手元に無い間は false で探査を止められる */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "接続")
	bool bConnectBicycle = true;

	/** @brief アームトラッカーの接続先 COM ポート指定（0 = 自動探査: COM1〜256 を順に試す。ASerial 規格 6-5 の自動探査に相当） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "接続", meta = (ClampMin = "0", ClampMax = "256"))
	int32 ArmTrackerComPortOverride = 0;

	/** @brief 自転車デバイスの接続先 COM ポート指定（0 = 自動探査） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "接続", meta = (ClampMin = "0", ClampMax = "256"))
	int32 BicycleComPortOverride = 0;

	/** @brief データ取得（ポーリング）周期 [秒]。ASerial は応答型のため常時ポーリングが必要 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "接続", meta = (ClampMin = "0.002", ClampMax = "0.1"))
	float PollIntervalSeconds = 0.008f;

	/** @brief 接続失敗/切断後の再接続試行間隔 [秒] */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "接続", meta = (ClampMin = "0.1", ClampMax = "10.0"))
	float ReconnectIntervalSeconds = 1.0f;

	/** @brief この秒数データが更新されなかったら古いデータとして無効扱いする [秒] */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "接続", meta = (ClampMin = "0.1", ClampMax = "10.0"))
	float DataStaleTimeoutSeconds = 1.0f;

	// ==================== 模擬データ（実機未完成向け） ====================

	/** @brief 模擬データモード（シリアルポートを開かず模擬データを流す）。実機接続時は false へ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "模擬データ", meta = (ConfigRestartRequired = "true"))
	bool bUseSimulator = true;

	/** @brief Windows の実機入力を BLE に切り替える。模擬モードを優先する。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "BLE")
	bool bUseBle = false;

	/** @brief 模擬データ: 各往復の下端保持時間 [秒]。Ready 状態の RequiredWaitTime(既定 2 秒) + α に合わせる */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "模擬データ", meta = (ClampMin = "0.5"))
	float SimBottomHoldSeconds = 2.5f;

	/** @brief 模擬データ: 手の上下速度（HandHeightPercent/秒）。HandUpDown の RecommendedSpeed(既定 0.2) に一致させると高スコア検証ができる */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "模擬データ", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float SimHandSpeedPercentPerSec = 0.2f;

	/** @brief 模擬データ: 1 サイクルの往復回数（HandUpDown の TargetUpAndDownCount 既定 5 回に対応） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "模擬データ", meta = (ClampMin = "1"))
	int32 SimSweepCountPerCycle = 5;

	/** @brief 模擬データ: 上端での保持時間 [秒]（矢印の待機位相を想定） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "模擬データ", meta = (ClampMin = "0.0"))
	float SimEndpointDwellSeconds = 0.8f;

	/** @brief 模擬データ: 自転車の基本 RPS（RPS×60 = RPM が判定帯内に収まる値。既定 0.8 → 48 RPM） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "模擬データ", meta = (ClampMin = "0.0"))
	float SimRpsBase = 0.8f;

	/** @brief 模擬データ: 自転車 RPS の振幅（Base±Amplitude の範囲で変動） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "模擬データ", meta = (ClampMin = "0.0"))
	float SimRpsAmplitude = 0.25f;

	/** @brief 模擬データ: 自転車 RPS 変動の周期 [秒] */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "模擬データ", meta = (ClampMin = "1.0"))
	float SimRpsWavePeriodSeconds = 6.0f;

	// 2026.09.11 Tanimura startーーーーーーーーーーーーーーーーーーーーーーーーーーー
	// ==================== 自転車デバイス仕様 ====================

	/**
	 * @brief 自転車デバイスの1回転あたりパルス数（等倍=1 / 2倍=2 / 4倍=4）。
	 * @note 実機の RPS(0x22) は1回転あたりこのパルス数分だけ加算されて報告されるため、
	 *       本値で割って実回転数へ換算する（2倍デバイスなら 0.5 倍）。
	 *       模擬データは元から実回転数の RPS を生成しているため換算対象外。
	 *       等倍デバイスへ戻す場合は 1 を指定する。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "自転車デバイス", meta = (ClampMin = "1", ClampMax = "64"))
	int32 BicyclePulsesPerRevolution = 2;
	// 2026.09.11 Tanimura endーーーーーーーーーーーーーーーーーーーーーーーーーーー

	// 2026.10.28 Lee startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
	/**
	 * @brief 自転車の正反方向を取り替える（既定 false = 反転しない）。
	 * @note デバイスの取付方向が想定と逆の場合に使用側（Bridge/Widget）へ正反对調を指示する
	 *       ためのスイッチ。本設定はスナップショット（FBicycleMotionSample）の保存値
	 *       （PhysDir/Phase は物理方向のまま）を変更せず、bDirectionInverted として回示するのみ。
	 *       旧フィールド（FBicycleSample.Direction 等）の意味には影響しない。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "自転車デバイス")
	bool bInvertBicycleDirection = false;
	// 2026.10.28 Lee endーーーーーーーーーーーーーーーーーーーーーーーーーーーーー

	// ==================== ASerial デバイス識別（既定値は仕様書バージョン2 準拠） ====================
	// ※ 前作『自転車でGo!』の DeviceManager(WiredDeviceID/WiredDeviceVer) と同様に、
	//    エディタから変更可能なプロパティとしている。実機ファームの報告する ID/Ver が
	//    仕様書と異なる場合でも、ここを実機値へ合わせれば再コンパイルなしで照合を通過できる。
	//   （照合は min=max の一致判定: サブシステムから Initialize(ID, Ver, Ver) として渡す）

	/** @brief アームトラッカーの DeviceID（仕様書: 0x02 = 2） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "ASerialデバイス識別", meta = (ClampMin = "0", ClampMax = "255"))
	int32 ArmTrackerDeviceId = 0x02;

	/** @brief アームトラッカーの DeviceVer（仕様書: 0x01 = 1）。実機の報告値との一致が必要 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "ASerialデバイス識別", meta = (ClampMin = "0", ClampMax = "255"))
	int32 ArmTrackerDeviceVer = 0x01;

	/** @brief 自転車デバイスの DeviceID（仕様書: 0x03 = 3） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "ASerialデバイス識別", meta = (ClampMin = "0", ClampMax = "255"))
	int32 BicycleDeviceId = 0x03;

	/** @brief 自転車デバイスの DeviceVer（仕様書: 0x02 = 2）。実機の報告値との一致が必要 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "ASerialデバイス識別", meta = (ClampMin = "0", ClampMax = "255"))
	int32 BicycleDeviceVer = 0x02;

	/** @brief アームトラッカー: オイラー角取得コマンド（仕様書: 0x21, 符号付き4Byte×3軸 X Y Z, 1000倍） */
	static constexpr uint8 ArmTrackerCmdGetEuler = 0x21;

	/** @brief アームトラッカー: クォータニオン取得コマンド（仕様書: 0x22, 符号付き4Byte×4成分 W X Y Z, 1000倍） */
	static constexpr uint8 ArmTrackerCmdGetQuat = 0x22;

	/** @brief アームトラッカー: キャリブレーションコマンド（仕様書: 0x20, 返答なし） */
	static constexpr uint8 ArmTrackerCmdCalibration = 0x20;

	/** @brief 自転車: RPM/RPS 更新フラグ取得コマンド（仕様書: 0x20, 符号なし1Byte） */
	static constexpr uint8 BicycleCmdGetUpdateFlag = 0x20;

	/** @brief 自転車: RPM 取得コマンド（仕様書: 0x21, 符号なし2Byte） */
	static constexpr uint8 BicycleCmdGetRpm = 0x21;

	/** @brief 自転車: RPS 取得コマンド（仕様書: 0x22, 符号付き4Byte, 100倍） */
	static constexpr uint8 BicycleCmdGetRps = 0x22;

	// 2026.10.28 Lee startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
	/**
	 * @brief 自転車: 状態フレーム（1 バイト, 0..3）の連続送信を開始するコマンド（0x22）。
	 * @note 仕様書 V2 では 0x22 = RPS 取得だが、2026-10-28 の実機計測（RPM標定資料）では
	 *       同コマンド送信後に 1 バイト状態フレームの連続送信へ切り替わる。値は同じ 0x22 で
	 *       旧定義（BicycleCmdGetRps）は意味を変えずに残す。接続確立後に 1 回だけ送る。
	 */
	static constexpr uint8 BicycleCmdGetState = 0x22;

	/** @brief 自転車: 心跳用デバイス情報リクエスト（ASerial 予約コマンド 0x01）。10 秒毎に送信し、
	 *       有効な情報応答（4 バイト・ID/Ver 一致）のみで通信生存を判定する */
	static constexpr uint8 BicycleCmdHeartbeat = 0x01;
	// 2026.10.28 Lee endーーーーーーーーーーーーーーーーーーーーーーーーーーーーー

	/** @brief 自転車: 回転方向取得コマンド（仕様書: 0x23, 符号なし1Byte, 1=正転/0=逆転） */
	static constexpr uint8 BicycleCmdGetDirection = 0x23;
};
