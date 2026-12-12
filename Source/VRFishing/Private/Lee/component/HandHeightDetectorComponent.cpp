// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/component/HandHeightDetectorComponent.h"
#include "GameFramework/Actor.h"
#include "Camera/CameraComponent.h"
#include "Math/UnrealMathUtility.h"
// Debug出力に必要なヘッダーをインクルード
#include "Engine/Engine.h"
#include "DrawDebugHelpers.h"

UHandHeightDetectorComponent::UHandHeightDetectorComponent()
{
	// 常駐センサとして毎フレーム自律 Tick する
	PrimaryComponentTick.bCanEverTick = true;
}

void UHandHeightDetectorComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (!Owner) return;

	// ブループリントで手動指定されていない場合、自動でカメラコンポーネントを取得する
	if (!CameraRef.IsValid())
	{
		CameraRef = Cast<UCameraComponent>(Owner->GetComponentByClass(UCameraComponent::StaticClass()));
	}
}

/** @brief 毎フレームのセンサ計算。外部データ注入パスと OpenXR HandTracking パスの 2 経路を持つ */
void UHandHeightDetectorComponent::TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ==================== 外部データソース（BLE IMU等）パス ====================
	if (bUseExternalData)
	{
		// HandRef の代わりに注入された値を使用
		HandHeightPercent = ExternalHeightPercent;

		// 正規化垂直速度（符号付き、正=上昇）を外部データから算出
		if (bHasPreviousPercent)
		{
			HandPercentSpeed = (HandHeightPercent - PreviousHandPercent) / FMath::Max(DeltaTime, SMALL_NUMBER);
		}
		else
		{
			// 最初のフレームは速度不明のため 0
			HandPercentSpeed = 0.0f;
		}
		PreviousHandPercent = HandHeightPercent;
		bHasPreviousPercent = true;

		// GetHandHeightBelowHeadCm() 用に仮想 Z 座標を計算
		if (CameraRef.IsValid())
		{
			CachedHeadZ = CameraRef->GetComponentLocation().Z;
			// HandHeightPercent(0=下,1=上) を BottomOffset〜-TopOffset にマッピング
			const float VirtualZOffset = FMath::Lerp(BottomOffset, -TopOffset, ExternalHeightPercent);
			CachedHandZ = CachedHeadZ - VirtualZOffset;
			bHasCachedHandZ = true;
		}

		// 速度の処理（注入された速度が有効な場合のみ。負値は「速度計算スキップ」の意味）
		if (ExternalSpeed >= 0.0f)
		{
			CurrentHandSpeed = ExternalSpeed;

			if (CurrentHandSpeed < MinGoodSpeed)
			{
				HandSpeedState = EHandSpeedState::TooSlow;
			}
			else if (CurrentHandSpeed > MaxGoodSpeed)
			{
				HandSpeedState = EHandSpeedState::TooFast;
			}
			else
			{
				HandSpeedState = EHandSpeedState::Good;
			}
		}

		ApplySessionHeightCalibration(DeltaTime);

		// Debug 表示（外部データモード時）
		if (bShowDebug && GEngine)
		{
			const TCHAR* StateText = TEXT("???");
			FColor StateColor = FColor::White;
			switch (HandSpeedState)
			{
			case EHandSpeedState::TooSlow:	StateText = TEXT("TOO SLOW");  StateColor = FColor::Yellow;  break;
			case EHandSpeedState::Good:		StateText = TEXT("GOOD");      StateColor = FColor::Green;   break;
			case EHandSpeedState::TooFast:	StateText = TEXT("TOO FAST");  StateColor = FColor::Red;     break;
			}

			FString DebugMsg = FString::Printf(
				TEXT("[EXT] Hand: %.2f%% | Speed: %.1f [%s]"),
				HandHeightPercent, CurrentHandSpeed, StateText);

			GEngine->AddOnScreenDebugMessage(1, 0.0f, StateColor, DebugMsg);
		}
		return;
	}

	// ==================== OpenXR HandTracking パス（変更禁止） ====================

	// 両方の必須コンポーネントが取得されていることを確認
	if (!CameraRef.IsValid() || !HandRef.IsValid())
	{
		return;
	}

	// ワールド座標系での手の位置を取得
	const FVector CurrentHandLocation = HandRef->GetComponentLocation();
	const float HeadZ = CameraRef->GetComponentLocation().Z;
	const float HandZ = CurrentHandLocation.Z;

	// cm 意味インターフェース用にキャッシュ
	CachedHeadZ = HeadZ;
	CachedHandZ = HandZ;
	bHasCachedHandZ = true;

	// 絶対高さの範囲を計算
	const float MinZ = HeadZ - BottomOffset;
	const float MaxZ = HeadZ + TopOffset;

	// Unreal C++の範囲マッピング関数を使用して、[0.0, 1.0]の範囲にマッピングおよびクランプ
	HandHeightPercent = FMath::GetMappedRangeValueClamped(
		FVector2D(MinZ, MaxZ),
		FVector2D(0.0f, 1.0f),
		HandZ
	);

	// ==================== 正規化垂直速度の計算 ====================

	if (bHasPreviousPercent)
	{
		// 前フレームからの正規化高さの差分を DeltaTime で割って垂直速度 (1/s) を算出
		HandPercentSpeed = (HandHeightPercent - PreviousHandPercent) / FMath::Max(DeltaTime, SMALL_NUMBER);
	}
	else
	{
		// 最初のフレームは速度不明のため 0
		HandPercentSpeed = 0.0f;
	}

	// 次のフレームのために現在の正規化高さを保存
	PreviousHandPercent = HandHeightPercent;
	bHasPreviousPercent = true;

	// ==================== 移動速度の計算 ====================

	if (bHasPreviousLocation)
	{
		// 前フレームからの移動距離を DeltaTime で割って速度 (cm/s) を算出
		const float Distance = FVector::Dist(CurrentHandLocation, PreviousHandLocation);
		CurrentHandSpeed = Distance / DeltaTime;

		// 速度を閾値と比較して状態を判定
		if (CurrentHandSpeed < MinGoodSpeed)
		{
			HandSpeedState = EHandSpeedState::TooSlow;
		}
		else if (CurrentHandSpeed > MaxGoodSpeed)
		{
			HandSpeedState = EHandSpeedState::TooFast;
		}
		else
		{
			HandSpeedState = EHandSpeedState::Good;
		}
	}

	// 次のフレームのために現在位置を保存
	PreviousHandLocation = CurrentHandLocation;
	bHasPreviousLocation = true;

	ApplySessionHeightCalibration(DeltaTime);

	// ==================== Debug 表示 ====================

	if (bShowDebug && GEngine)
	{
		const TCHAR* StateText = TEXT("???");
		FColor StateColor = FColor::White;
		switch (HandSpeedState)
		{
		case EHandSpeedState::TooSlow:	StateText = TEXT("TOO SLOW");  StateColor = FColor::Yellow;  break;
		case EHandSpeedState::Good:		StateText = TEXT("GOOD");      StateColor = FColor::Green;   break;
		case EHandSpeedState::TooFast:	StateText = TEXT("TOO FAST");  StateColor = FColor::Red;     break;
		}

		FString DebugMsg = FString::Printf(
			TEXT("Hand: %.2f%% | Speed: %.1f cm/s [%s] | Hand Z: %.1f | Head Z: %.1f"),
			HandHeightPercent, CurrentHandSpeed, StateText, HandZ, HeadZ);

		GEngine->AddOnScreenDebugMessage(1, 0.0f, StateColor, DebugMsg);
	}
}

bool UHandHeightDetectorComponent::SetSessionHeightCalibration(
	float InLowPercent, float InHighPercent, bool bInUsesExternalData)
{
	if (!FMath::IsFinite(InLowPercent) || !FMath::IsFinite(InHighPercent)
		|| InLowPercent < 0.0f || InHighPercent > 1.0f || InHighPercent - InLowPercent <= UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}

	bHasSessionHeightCalibration = true;
	bCalibrationUsesExternalData = bInUsesExternalData;
	CalibrationLowPercent = InLowPercent;
	CalibrationHighPercent = InHighPercent;

	/** @brief 現在の表示値だけに即時反映する。元の値と速度の差分基準は保持する */
	if (bHasPreviousPercent)
	{
		HandHeightPercent = GetCalibratedHandHeight(RawHandHeightPercent, bPublishedFromExternalData);
	}
	HandPercentSpeed = 0.0f;
	return true;
}

void UHandHeightDetectorComponent::ApplySessionHeightCalibration(float DeltaTime)
{
	const float LastRawPercent = RawHandHeightPercent;
	const bool bSourceChanged = bPublishedFromExternalData != bUseExternalData;
	RawHandHeightPercent = HandHeightPercent;
	bPublishedFromExternalData = bUseExternalData;

	if (!bHasSessionHeightCalibration)
	{
		return;
	}

	if (bSourceChanged)
	{
		HandPercentSpeed = 0.0f;
	}
	if (bPublishedFromExternalData != bCalibrationUsesExternalData)
	{
		return;
	}

	HandHeightPercent = GetCalibratedHandHeight(RawHandHeightPercent, bPublishedFromExternalData);
	if (!bSourceChanged)
	{
		const float LastCalibratedPercent = GetCalibratedHandHeight(LastRawPercent, bPublishedFromExternalData);
		HandPercentSpeed = (HandHeightPercent - LastCalibratedPercent) / FMath::Max(DeltaTime, SMALL_NUMBER);
	}
}

float UHandHeightDetectorComponent::GetCalibratedHandHeight(float InRawPercent, bool bInUsesExternalData) const
{
	if (!bHasSessionHeightCalibration || bInUsesExternalData != bCalibrationUsesExternalData)
	{
		return InRawPercent;
	}
	return FMath::Clamp((InRawPercent - CalibrationLowPercent) / (CalibrationHighPercent - CalibrationLowPercent), 0.0f, 1.0f);
}

float UHandHeightDetectorComponent::GetHandHeightBelowHeadCm() const
{
	// 正 = 手が頭より下にある
	return CachedHeadZ - CachedHandZ;
}

bool UHandHeightDetectorComponent::GetEffectiveHandZCm(float& OutHandZCm) const
{
	// 両データ経路（HandRef 実測 / 外部注入の仮想 Z）で共通に書き込まれるキャッシュを返す
	OutHandZCm = CachedHandZ;
	return bHasCachedHandZ;
}

void UHandHeightDetectorComponent::SetExternalHandData(float InHeightPercent, float InSpeed)
{
	ExternalHeightPercent = FMath::Clamp(InHeightPercent, 0.0f, 1.0f);
	ExternalSpeed = InSpeed;
	bUseExternalData = true;
}

void UHandHeightDetectorComponent::ClearExternalHandData()
{
	bUseExternalData = false;
	ExternalHeightPercent = 0.0f;
	ExternalSpeed = 0.0f;
}
