// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/component/FishingStateHandUpDown.h"
#include "Lee/component/HandHeightDetectorComponent.h"
#include "VRFishingLog.h"
#include "GameFramework/Actor.h"
// 2026.09.09 谷村 startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
#include "Engine/World.h"
#include "Tanimura/FishingGameModeBase.h"
// 2026.09.09 谷村 endーーーーーーーーーーーーーーーーーーーーーーーーーーーーー

UFishingStateHandUpDown::UFishingStateHandUpDown()
{
	// ステート単体でのTickは無効化（Manager経由でUpdateStateが呼ばれる）
	PrimaryComponentTick.bCanEverTick = false;
}

/** @brief 状態突入処理。カウンタ・矢印・スコア・失敗検知の全内部状態を初期化しセンサを解決する */
void UFishingStateHandUpDown::EnterState()
{
	Super::EnterState();

	// カウンターと状態フラグを初期化
	CurrentUpAndDownCount = 0;
	bIsHandAtTop = false;
	bIsCompleted = false;

	// 矢印状態を初期化
	ArrowPosition = 0.0f;
	//ArrowState = EFishArrowState::MovingUp;
	// 2026.12.01 Lee startーーー チュートリアル練習は下端待ちから開始する ーーー
	// 練習は「手を下端へ下ろしてから上げる」に合わせたい。下端待ちから始めると手が下端へ届くまで
	// 矢印は動かず（本編の下端待ちと同一の更新）、届いた時点で上昇へ切り替わる。本編は従来どおり上昇開始
	ArrowState = bTutorialPractice ? EFishArrowState::WaitingAtBottom : EFishArrowState::MovingUp;
	// 2026.12.01 Lee endーーー

	// スコア状態を初期化
	CurrentScore = 0.0f;
	FinalScore = 0.0f;
	TotalQualitySum = 0.0f;
	TotalFrameCount = 0;

	// センサを所有者から取得（未取得の場合のみ）
	if (!Detector.IsValid() && GetOwner())
	{
		Detector = GetOwner()->FindComponentByClass<UHandHeightDetectorComponent>();
	}

	// 失敗検知状態を初期化
	FailTimeAccumulated = 0.0f;
	bIsFailed = false;

	// 2026.09.09 谷村 startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
	// 残り運動時間をGameModeの現在レベルから初期化（回数ベース→時間ベース完了へ移行）
	RemainingExerciseSeconds = 20.0f;
	const UWorld* World = GetWorld();
	AFishingGameModeBase* GameMode = nullptr;
	if (World) {
		GameMode = World->GetAuthGameMode<AFishingGameModeBase>();
	}
	if (GameMode) {
		RemainingExerciseSeconds = GameMode->GetCurrentExerciseSeconds();
	}
	// 2026.09.09 谷村 endーーーーーーーーーーーーーーーーーーーーーーーーーーーーー
}

/** @brief 毎フレーム処理。矢印更新 → スコア計算 → 上下カウント判定 → 失敗検知 の固定順で進める */
void UFishingStateHandUpDown::UpdateState(float DeltaTime)
{
	Super::UpdateState(DeltaTime);

	// 処理完了済みなら判定を行わない（二重発火防止）
	if (bIsCompleted)
	{
		return;
	}

	// センサが取得できていない場合は判定不可
	if (!Detector.IsValid())
	{
		return;
	}

	// 2026.12.01 Lee startーーー チュートリアル練習で案内を止めている間は何も更新しない ーーー
	// 通過後の提示中に矢印が再び動き出さないようにする（表示は現在の値で保たれる）
	if (bTutorialGuideHeld)
	{
		return;
	}
	// 2026.12.01 Lee endーーー

	const float HandHeightPercent = Detector->HandHeightPercent;
	const float HandPercentSpeed = Detector->HandPercentSpeed;

	// ==================== 1. 矢印状態の更新 ====================
	TickArrow(DeltaTime, HandHeightPercent);

	// ==================== 2. スコア計算（毎フレーム） ====================

	// 矢印の位相に応じて誤差の定義を切り替える
	//  - 移動位相: 手の垂直速度と推奨速度の差（符号付きのため、方向が逆だと大きく減点）
	//  - 待機位相: 手の位置と矢印位置の差（手が端点に到達しているかを評価。中間で停止する不正を防止）
	float Error;
	switch (ArrowState)
	{
	case EFishArrowState::MovingUp:
		Error = FMath::Abs(HandPercentSpeed - RecommendedSpeed);
		break;

	case EFishArrowState::MovingDown:
		Error = FMath::Abs(HandPercentSpeed + RecommendedSpeed);
		break;

	case EFishArrowState::WaitingAtTop:
	case EFishArrowState::WaitingAtBottom:
		Error = FMath::Abs(HandHeightPercent - ArrowPosition);
		break;

	default:
		Error = 1.0f;
		break;
	}

	const float MatchQuality = CalcMatchQuality(Error);

	TotalQualitySum += MatchQuality;
	TotalFrameCount++;

	const float Alpha = FMath::Clamp(ScoreSmoothingFactor * DeltaTime, 0.0f, 1.0f);
	CurrentScore = FMath::Lerp(CurrentScore, MatchQuality * 100.0f, Alpha);

	// ==================== 3. 腕上下回数の判定 ====================

	// 2026.09.19 Tanimura startーーーーーーーーーーーーーーーーーーーーーーーーーーー
	// 手の往復（上端到達→下端到達で1回）でのカウントを廃止し、
	// 矢印ガイドの単程移動（上端到達・下端到達のたびに1回）でのカウントへ変更した。
	// 加算処理は TickArrow() 内で行うため、ここでの判定は不要となる。
	//	if (!bIsHandAtTop && HandHeightPercent >= UpperThresholdPercent)
	//	{
	//		// 手が上端領域に到達
	//		bIsHandAtTop = true;
	//	}
	//	else if (bIsHandAtTop && HandHeightPercent <= LowerThresholdPercent)
	//	{
	//		// 上端に到達した状態から下端領域まで下がったため 1 回とカウント
	//		bIsHandAtTop = false;
	//		CurrentUpAndDownCount++;
	//
	// 2026.09.09 谷村 startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
	// 回数到達での完了判定を廃止し、下記3.5の時間ベース完了へ移行する
	//		// 目標回数に達したらステート完了を通知
	//		if (CurrentUpAndDownCount >= TargetUpAndDownCount)
	//		{
	//			// 最終スコアを全フレームの真の平均から算出
	//			FinalScore = (TotalFrameCount > 0) ? (TotalQualitySum / TotalFrameCount) * 100.0f : 0.0f;
	//
	//			bIsCompleted = true;
	//			OnFishingStateCompleted.Broadcast(true);
	//		}
	// 2026.09.09 谷村 endーーーーーーーーーーーーーーーーーーーーーーーーーーーーー
	//	}
	// 2026.09.19 Tanimura endーーーーーーーーーーーーーーーーーーーーーーーーーーー

	// 2026.09.09 谷村 startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
	//bIsCompleted = true;
	//OnFishingStateCompleted.Broadcast(true);

	// ==================== 3.5 運動時間での完了判定 ====================

	// 2026.11.30 Lee startーーー チュートリアル練習モードは計時と時間完了だけ停止 ーーー
	// 矢印・スコア・往復カウントの運動更新と失敗検知（下記 4.）は本編どおり。
	// 時間での成功完了を行わない分、成否はチュートリアル側が主導する
	if (!bTutorialPractice)
	{
	// 2026.11.30 Lee endーーー
		// 残り運動時間を減算し、0以下になったら時間ベースで成功として完了する
		RemainingExerciseSeconds -= DeltaTime;
		if (RemainingExerciseSeconds <= 0.0f) {
			RemainingExerciseSeconds = 0.0f;

			// 最終スコアを全フレームの真の平均から算出
			if (TotalFrameCount > 0) {
				FinalScore = (TotalQualitySum / TotalFrameCount) * 100.0f;
			}
			else {
				FinalScore = 0.0f;
			}

			bIsCompleted = true;
			OnFishingStateCompleted.Broadcast(true);
		}
	// 2026.11.30 Lee startーーー
	}
	// 2026.11.30 Lee endーーー
	// 2026.09.09 谷村 endーーーーーーーーーーーーーーーーーーーーーーーーーーーーー

	// ==================== 4. 失敗検知（過速・過遅） ====================

	// 低品質フレームの連続時間を累積（回復でリセット）
	if (MatchQuality < FailQualityThreshold)
	{
		FailTimeAccumulated += DeltaTime;
	}
	else
	{
		FailTimeAccumulated = 0.0f;
	}

	// 失敗発動（bIsCompleted ガード: 乱れ動作中にカウントが偶然達した場合の二重発火防止。成功優先）
	//if (!bIsCompleted && FailTimeAccumulated >= FailTimeSeconds)
	// 2026.12.01 Lee startーーー チュートリアル練習では持続的低品質による失敗を発動しない ーーー
	// 矢印より速く・遅く動いても練習は続行し、矯正はチュートリアル側の提示で行う
	if (!bTutorialPractice && !bIsCompleted && FailTimeAccumulated >= FailTimeSeconds)
	// 2026.12.01 Lee endーーー
	{
		HandleFailure();
	}
}

/** @brief 状態退出処理。全出力変数・内部状態をリセットする（次セットに持ち越さない） */
void UFishingStateHandUpDown::ExitState()
{
	Super::ExitState();

	// 変数リセット
	CurrentUpAndDownCount = 0;
	bIsHandAtTop = false;
	bIsCompleted = false;

	// 矢印状態をリセット
	ArrowPosition = 0.0f;
	ArrowState = EFishArrowState::MovingUp;

	// スコア状態をリセット
	CurrentScore = 0.0f;
	FinalScore = 0.0f;
	TotalQualitySum = 0.0f;
	TotalFrameCount = 0;

	// 失敗検知状態をリセット
	FailTimeAccumulated = 0.0f;
	bIsFailed = false;

	// 2026.09.09 谷村 startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
	// 残り運動時間をリセット（次回EnterStateでGameModeから再設定）
	RemainingExerciseSeconds = 0.0f;
	// 2026.09.09 谷村 endーーーーーーーーーーーーーーーーーーーーーーーーーーーーー
}

FString UFishingStateHandUpDown::GetStateDisplayName() const
{
	// 2026.08.26 Lee：ステップバー表示を子ども向けのひらがな励まし表現へ変更（旧: 上下運動）
	return TEXT("うでをあげさげ！");
}

// 2026.09.08 谷村 startーーーーーーーーーーーーーーーーーーーーーーーーーーーー
bool UFishingStateHandUpDown::IsTimeCountingState() const
{
	// 上下運動中は残り時間を進める
	return true;
}
// 2026.09.08 谷村 endーーーーーーーーーーーーーーーーーーーーーーーーーーーーー

float UFishingStateHandUpDown::CalcMatchQuality(float Error) const
{
	// 誤差が perfect 以下なら満点、fail 以上なら 0 点、間は線形補間
	if (Error <= ScoringPerfectThreshold)
	{
		return 1.0f;
	}
	if (Error >= ScoringFailThreshold)
	{
		return 0.0f;
	}
	return 1.0f - (Error - ScoringPerfectThreshold) / (ScoringFailThreshold - ScoringPerfectThreshold);
}

void UFishingStateHandUpDown::HandleFailure()
{
	// 二重発火防止
	bIsCompleted = true;
	bIsFailed = true;

	// 失敗時も最終スコアを残す（UI表示用）
	FinalScore = (TotalFrameCount > 0) ? (TotalQualitySum / TotalFrameCount) * 100.0f : 0.0f;

	UE_LOG(LogFishing, Warning, TEXT("[FishingState] HandUpDown Failed: 過速または過遅が %.1f 秒継続 (FinalScore=%.0f)"),
		FailTimeSeconds, FinalScore);

	// 基底クラスの成功/失敗通知デリゲートで失敗を外部へ通知（Reelステートの JudgeRPM と同じ方式）。
	// 遷移先はリスナー（VRPawn）側が決定するため、ここでは遷移しない。
	// ※リスナーのハンドラー内で ChangeState が呼ばれると ExitState() により本状態の出力変数が
	//   リセットされるため、Broadcast より前に出力変数（FinalScore 等）を確定させておくこと。
	OnFishingStateCompleted.Broadcast(false);
}

void UFishingStateHandUpDown::TickArrow(float InDeltaTime, float HandPercent)
{
	// 本編のガイドは目盛り全域 [0, 1] を往復する。移動と待ちの更新は共用の純関数へ委譲し、
	// 端に到達したフレームだけ単程回数を加算する
	if (UpdateArrowGuide(ArrowPosition, ArrowState, 0.0f, 1.0f, RecommendedSpeed, ArrowWaitThreshold, HandPercent, InDeltaTime))
	{
			// 2026.09.19 Tanimura startーーーーーーーーーーーーーーーーーーーーーーーーーーー
			// 矢印が上端／下端まで移動しきった「単程1回」として加算する
			CurrentUpAndDownCount++;
			// 2026.09.19 Tanimura endーーーーーーーーーーーーーーーーーーーーーーーーーーー
	}
}

bool UFishingStateHandUpDown::UpdateArrowGuide(float& InOutPosition, EFishArrowState& InOutState, float InLow, float InHigh,
	float InSpeedPerSec, float InWaitThresholdRatio, float InHandPercent, float InDeltaTime)
{
	// 端で待つ判定幅は範囲幅に比例させる（範囲が狭くても上端・下端の判定帯が重ならない）
	const float WaitTolerance = (InHigh - InLow) * InWaitThresholdRatio;

	switch (InOutState)
	{
	case EFishArrowState::MovingUp:
		InOutPosition += InSpeedPerSec * InDeltaTime;
		if (InOutPosition >= InHigh)
		{
			InOutPosition = InHigh;
			InOutState = EFishArrowState::WaitingAtTop;
			return true;
		}
		break;

	case EFishArrowState::WaitingAtTop:
		// 手が端へ追いつくのを待ってから折り返す（このフレームで移動はしない）
		if (InHandPercent >= (InHigh - WaitTolerance))
		{
			InOutState = EFishArrowState::MovingDown;
		}
		break;

	case EFishArrowState::MovingDown:
		InOutPosition -= InSpeedPerSec * InDeltaTime;
		if (InOutPosition <= InLow)
		{
			InOutPosition = InLow;
			InOutState = EFishArrowState::WaitingAtBottom;
			return true;
		}
		break;

	case EFishArrowState::WaitingAtBottom:
		if (InHandPercent <= (InLow + WaitTolerance))
		{
			InOutState = EFishArrowState::MovingUp;
		}
		break;
	}
	return false;
}
