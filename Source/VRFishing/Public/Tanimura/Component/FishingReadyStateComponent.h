// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Tanimura/Component/FishingStateComponentBase.h"
#include "FishingReadyStateComponent.generated.h"

// 2026.07.29 Lee startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
class UHandHeightDetectorComponent;
// 2026.07.29 Lee endーーーーーーーーーーーーーーーーーーーーーーーーーーーー

/**
 * ゲーム開始直後の「準備モード」
 * HUDを基準に、指定の高さ(初期値50cm)より低い位置で数秒(初期値2秒)待つと、次のモードへ
 * (2026.09.03 Lee: 実機デバイスは正規化 0% を下回らないため、正規化手高率 20% 以下のキープ判定へ変更)
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class VRFISHING_API UFishingReadyStateComponent : public UFishingStateComponentBase
{
    GENERATED_BODY()

public:
    UFishingReadyStateComponent();

	// 基底クラスのメンバ関数をオーバーライド
    virtual void EnterState() override;                 // ステート開始時の処理
    virtual void UpdateState(float DeltaTime) override; // ステート更新時の処理
    virtual void ExitState() override;                  // ステート終了時の処理
    // 2026.08.05 Lee startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
    virtual FString GetStateDisplayName() const override; // ステートの表示名（ログ・UI表示用）
    // 2026.08.05 Lee endーーーーーーーーーーーーーーーーーーーーーーーーーーーー

    // 2026.12.01 Lee startーーー チュートリアル表示用の読み取り専用インターフェース ーーー
    /**
     * @brief 現在の「下ろしている」累積秒と、完了に必要な秒を返す（C++ 専用・読み取りのみ）。
     * @param OutElapsedSeconds 条件を満たしている累積時間 [秒]（条件が切れると本編の規則どおり 0 に戻る）
     * @param OutRequiredSeconds 完了に必要な保持時間 [秒]（RequiredWaitTime の現在値）
     * @note チュートリアルが残り時間の表示を本編と同じ計時で組み立てるために使う。判定・計時は本編どおり
     */
    void GetWaitProgress(float& OutElapsedSeconds, float& OutRequiredSeconds) const
    {
        OutElapsedSeconds = CurrentWaitTime;
        OutRequiredSeconds = RequiredWaitTime;
    }
    // 2026.12.01 Lee endーーーーーーーーーーーーーーーーーーーーーーーーーーーー

protected:
    // 右手の現在位置を取得
    UFUNCTION(BlueprintCallable, Category = "Fishing|Ready")
    FVector GetRightHandLocation() const;

    // HUD/カメラの現在位置を取得
    UFUNCTION(BlueprintCallable, Category = "Fishing|Ready")
    FVector GetHUDLocation() const;

	// 準備完了（手を下ろしている）と判定する、HUDとの下向き距離 (cm)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fishing|Ready")
    float RequiredDownDistance = 50.0f;

    // 2026.09.03 Lee startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
	// 準備完了（手を下ろしている）と判定する、正規化手高率のしきい値 (0.0=下限 〜 1.0=上限)。
	// 実機デバイスは正規化 0% を下回らないため、RequiredDownDistance の cm 判定からこちらへ変更
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fishing|Ready")
    float RequiredDownPercent = 0.2f;
    // 2026.09.03 Lee endーーーーーーーーーーーーーーーーーーーーーーーーーーーー

	// 次のステートに進むために、準備完了状態でキープしなければいけない時間 (秒)
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fishing|Ready")
    float RequiredWaitTime = 2.0f;

    // 2026.07.29 Lee startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
    // 手部運動センサへの参照（未取得時は所有者から FindComponentByClass で取得）
    UPROPERTY(Transient, BlueprintReadOnly, Category = "Fishing|Ready")
    TWeakObjectPtr<UHandHeightDetectorComponent> HandHeightDetector;
    // 2026.07.29 Lee endーーーーーーーーーーーーーーーーーーーーーーーーーーーー

private:
    // 条件を満たしている累積時間
    float CurrentWaitTime;

    // 完了フラグ
    bool bIsCompleted;
};