// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/Actor/FishingTutorialGameMode.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/WidgetComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Lee/Actor/FishingTutorialPanelActor.h"
#include "Lee/component/ArmTrackerBridgeComponent.h"
#include "Lee/component/BicycleBridgeComponent.h"
#include "Lee/component/HandHeightDetectorComponent.h"
#include "Lee/device/FishingWiredDeviceSettings.h"
#include "Lee/device/FishingWiredDeviceSubsystem.h"
#include "Lee/widget/FishingTutorialPanelWidget.h"
#include "Lee/widget/ReelRPMThresholdReader.h"
#include "Sound/SoundBase.h"
#include "Tanimura/Component/FishingCatchingStateComponent.h"
#include "Tanimura/Component/FishingReadyStateComponent.h"
#include "Tanimura/Component/FishingReelStateComponent.h"
#include "Tanimura/Component/FishingStateManagerComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"
#include "VRFishingLog.h"

namespace
{
	/** @brief 矯正音（遅すぎ／速すぎ）を鳴らす最小間隔 [秒]。同一時間に 1 本だけの運用と対にする */
	constexpr double CorrectionCueMinIntervalSec = 1.0;

	/** @brief 反射読み取り失敗時の Ready 閾値フォールバック（正式コンポーネントの既定値と同一） */
	constexpr float FallbackReadyDownPercent = 0.2f;

	/** @brief 反射読み取り失敗時のつりあげ距離フォールバック [cm]（正式コンポーネントの既定値と同一） */
	constexpr float FallbackCatchingUpDistance = 20.0f;

	/** @brief 緩入緩出（0〜1 を滑らかな S 字でつなぐ。見本の腕と針の動きに使う） */
	float SmoothEase(float InValue)
	{
		const float T = FMath::Clamp(InValue, 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	/** @brief センサの手位置が有効なときだけ現在値を読む（未初期化の 0% を実データとして扱わない） */
	bool ReadHandPercent(const UHandHeightDetectorComponent* InDetector, float& OutPercent)
	{
		float IgnoredHandZCm = 0.0f;
		if (!InDetector || !InDetector->GetEffectiveHandZCm(IgnoredHandZCm))
		{
			return false;
		}
		OutPercent = InDetector->HandHeightPercent;
		return true;
	}

	/** @brief 段の表示名（ログ用） */
	const TCHAR* SegmentTag(ETutorialSegment InSegment)
	{
		switch (InSegment)
		{
		case ETutorialSegment::Ready:      return TEXT("Ready");
		case ETutorialSegment::HandUpDown: return TEXT("HandUpDown");
		case ETutorialSegment::Reel:       return TEXT("Reel");
		case ETutorialSegment::Catching:   return TEXT("Catching");
		default:                           return TEXT("Unknown");
		}
	}

	/** @brief 段のタイトルの文案 */
	const FText& ResolveSegmentTitle(const FTutorialPromptTexts& InTexts, ETutorialSegment InSegment)
	{
		switch (InSegment)
		{
		case ETutorialSegment::Ready:      return InTexts.ReadyTitle;
		case ETutorialSegment::HandUpDown: return InTexts.HandUpDownTitle;
		case ETutorialSegment::Reel:       return InTexts.ReelTitle;
		case ETutorialSegment::Catching:   return InTexts.CatchingTitle;
		default:                           return FText::GetEmpty();
		}
	}

	/** @brief 段の見本の説明の文案 */
	const FText& ResolveSegmentDemoText(const FTutorialPromptTexts& InTexts, ETutorialSegment InSegment)
	{
		switch (InSegment)
		{
		case ETutorialSegment::Ready:      return InTexts.ReadyDemo;
		case ETutorialSegment::HandUpDown: return InTexts.HandUpDownDemo;
		case ETutorialSegment::Reel:       return InTexts.ReelDemo;
		case ETutorialSegment::Catching:   return InTexts.CatchingDemo;
		default:                           return FText::GetEmpty();
		}
	}

	/** @brief 段の練習の説明の文案（デスクトップ専用の言い分けは廃止し 1 本に統一） */
	const FText& ResolveSegmentPracticeText(const FTutorialPromptTexts& InTexts, ETutorialSegment InSegment)
	{
		switch (InSegment)
		{
		case ETutorialSegment::Ready:      return InTexts.ReadyPractice;
		case ETutorialSegment::HandUpDown: return InTexts.HandUpDownPractice;
		case ETutorialSegment::Reel:       return InTexts.ReelPractice;
		case ETutorialSegment::Catching:   return InTexts.CatchingPractice;
		default:                           return FText::GetEmpty();
		}
	}

	/** @brief 通過後の「つぎは…」の文案（最終段は完了の一文） */
	const FText& ResolveSegmentNextText(const FTutorialPromptTexts& InTexts, ETutorialSegment InSegment)
	{
		switch (InSegment)
		{
		case ETutorialSegment::Ready:      return InTexts.ReadyNext;
		case ETutorialSegment::HandUpDown: return InTexts.HandUpDownNext;
		case ETutorialSegment::Reel:       return InTexts.ReelNext;
		case ETutorialSegment::Catching:
		default:
			return InTexts.Completed;
		}
	}
}

// ==================== 文案の既定値 ====================

FTutorialPromptTexts::FTutorialPromptTexts()
{
	// 定稿文案（日本語・子ども向けのひらがな）。動作の指示は「て」と「ペダルを こぐ」に統一し、
	// デスクトップ専用の操作（マウス／ホイール）の言い分けは廃止した。Namespace と Key はローカライズ収集の識別子
	Demo                   = NSLOCTEXT("VRFishingTutorial", "Common.Demo", "おてほんを みよう");
	Practice               = NSLOCTEXT("VRFishingTutorial", "Common.Practice", "きみの ばん！");
	DemoBadge              = NSLOCTEXT("VRFishingTutorial", "Common.DemoBadge", "おてほん");
	PracticeBadge          = NSLOCTEXT("VRFishingTutorial", "Common.PracticeBadge", "きみの ばん");
	Passed                 = NSLOCTEXT("VRFishingTutorial", "Common.Passed", "できた！");
	ArmDeviceWait          = NSLOCTEXT("VRFishingTutorial", "Common.ArmDeviceWait", "うでの センサーを たしかめてね。");
	BicycleDeviceWait      = NSLOCTEXT("VRFishingTutorial", "Common.BicycleDeviceWait", "じてんしゃが つながっているか たしかめてね。");
	Completed              = NSLOCTEXT("VRFishingTutorial", "Common.Completed", "つりの れんしゅうが おわったよ！");
	ReplayDesktop          = NSLOCTEXT("VRFishingTutorial", "Common.ReplayDesktop", "もういちど やるなら、Rキーを おしてね。");
	ReplayHeadset          = NSLOCTEXT("VRFishingTutorial", "Common.ReplayHeadset", "もういちど やるなら、みぎの Aボタンを おしてね。");

	ReadyTitle             = NSLOCTEXT("VRFishingTutorial", "Ready.Title", "てを おろそう");
	ReadyDemo              = NSLOCTEXT("VRFishingTutorial", "Ready.Demo", "せんより したに てを おろして、そのまま まつよ。");
	ReadyPractice          = NSLOCTEXT("VRFishingTutorial", "Ready.Practice", "せんの したまで てを おろして、うごかさずに まとう。");
	ReadyHold              = NSLOCTEXT("VRFishingTutorial", "Ready.Hold", "そのまま。あと {Seconds} びょう。");
	ReadyHoldInterrupted   = NSLOCTEXT("VRFishingTutorial", "Ready.HoldInterrupted", "もういちど、せんの したまで おろそう。");
	ReadyNext              = NSLOCTEXT("VRFishingTutorial", "Ready.Next", "つぎは てを あげたり おろしたり するよ。");

	// 上下運動の通常の案内は、動く目標（破線＝矢印）に合わせる言い方「はせんに あわせて」で統一する。
	// 矯正は 2 行のカード 1 枚で、見出しを共用して説明文で速さの方向を伝える（2026-12-01 変更）
	HandUpDownTitle        = NSLOCTEXT("VRFishingTutorial", "HandUpDown.Title", "ての あげさげ");
	HandUpDownDemo         = NSLOCTEXT("VRFishingTutorial", "HandUpDown.Demo", "はせんに あわせて、てを あげて おろすよ。");
	HandUpDownPractice     = NSLOCTEXT("VRFishingTutorial", "HandUpDown.Practice", "はせんに あわせて、てを あげて おろそう。");
	HandUpDownStartLow     = NSLOCTEXT("VRFishingTutorial", "HandUpDown.StartLow", "まずは てを したの めじるしまで おろそう。");
	HandUpDownRise         = NSLOCTEXT("VRFishingTutorial", "HandUpDown.Rise", "はせんに あわせて、てを あげよう。");
	HandUpDownLower        = NSLOCTEXT("VRFishingTutorial", "HandUpDown.Lower", "こんどは、はせんに あわせて、てを おろそう。");
	HandUpDownUpperTarget  = NSLOCTEXT("VRFishingTutorial", "HandUpDown.UpperTarget", "うえの めじるしまで あげよう。");
	HandUpDownLowerTarget  = NSLOCTEXT("VRFishingTutorial", "HandUpDown.LowerTarget", "したの めじるしまで おろそう。");
	HandUpDownMatchGuide   = NSLOCTEXT("VRFishingTutorial", "HandUpDown.MatchGuide", "はせんに あわせよう");
	HandUpDownBehindGuide  = NSLOCTEXT("VRFishingTutorial", "HandUpDown.BehindGuide", "すこし はやく てを うごかそう。");
	HandUpDownAheadOfGuide = NSLOCTEXT("VRFishingTutorial", "HandUpDown.AheadOfGuide", "すこし ゆっくり てを うごかそう。");
	HandUpDownNext         = NSLOCTEXT("VRFishingTutorial", "HandUpDown.Next", "つぎは ペダルを こぐよ。");

	ReelTitle              = NSLOCTEXT("VRFishingTutorial", "Reel.Title", "ペダルを こごう");
	ReelGaugeLabel         = NSLOCTEXT("VRFishingTutorial", "Reel.GaugeLabel", "はやさ");
	ReelDemo               = NSLOCTEXT("VRFishingTutorial", "Reel.Demo", "あしを ペダルに のせて、まえに こぐよ。");
	ReelPractice           = NSLOCTEXT("VRFishingTutorial", "Reel.Practice", "まえに こいで、はりを みどりに たもとう。");
	ReelStart              = NSLOCTEXT("VRFishingTutorial", "Reel.Start", "ペダルを まえに こいでみよう。");
	ReelMeasuring          = NSLOCTEXT("VRFishingTutorial", "Reel.Measuring", "はやさを はかっているよ。");
	ReelKeepSpeedTitle     = NSLOCTEXT("VRFishingTutorial", "Reel.KeepSpeedTitle", "その はやさで！");
	ReelKeepSpeed          = NSLOCTEXT("VRFishingTutorial", "Reel.KeepSpeed", "もう ひとまわし しよう。");
	ReelTooSlow            = NSLOCTEXT("VRFishingTutorial", "Reel.TooSlow", "もう すこし はやく。");
	ReelTooFast            = NSLOCTEXT("VRFishingTutorial", "Reel.TooFast", "もう すこし ゆっくり。");
	ReelReverse            = NSLOCTEXT("VRFishingTutorial", "Reel.Reverse", "ぎゃくに まわっているよ。まえに こごう。");
	ReelStopped            = NSLOCTEXT("VRFishingTutorial", "Reel.Stopped", "もういちど、まえに こぎはじめよう。");
	ReelNext               = NSLOCTEXT("VRFishingTutorial", "Reel.Next", "さいごに てを あげて、つりあげるよ。");

	CatchingTitle          = NSLOCTEXT("VRFishingTutorial", "Catching.Title", "つりあげよう");
	CatchingDemo           = NSLOCTEXT("VRFishingTutorial", "Catching.Demo", "あたまより うえの せんまで、てを あげるよ。");
	CatchingPractice       = NSLOCTEXT("VRFishingTutorial", "Catching.Practice", "てを あげて、あたまより うえの せんを こえよう。");
	CatchingLowerToStart   = NSLOCTEXT("VRFishingTutorial", "Catching.LowerToStart", "いちど せんより したに おろしてから、てを あげよう。");
}

// ==================== 生成・破棄 ====================

AFishingTutorialGameMode::AFishingTutorialGameMode()
{
	// 段進行（Intro／Practice／Passed の切替と監視）のため Actor Tick を有効化する
	PrimaryActorTick.bCanEverTick = true;

	// 正式 Pawn（BP_XRPawn）を硬参照で既定 Pawn へ指定する（ソフト参照では cook 収録されないため）
	static ConstructorHelpers::FClassFinder<APawn> FormalPawnFinder(
		TEXT("/Game/XRFramework/Blueprints/BP_XRPawn"));
	if (FormalPawnFinder.Succeeded())
	{
		DefaultPawnClass = FormalPawnFinder.Class;
	}

	// 再練習入力（A ボタン）。マッピングは正式 Pawn 側の IMC を通じて届く
	static ConstructorHelpers::FObjectFinder<UInputAction> RestartActionFinder(
		TEXT("/Game/Input/Actions/IA_DebugTitleConfirm.IA_DebugTitleConfirm"));
	if (RestartActionFinder.Succeeded())
	{
		RestartAction = RestartActionFinder.Object;
	}

	// チュートリアル専用音源（硬参照で cook 収録を保証する）
	static ConstructorHelpers::FObjectFinder<USoundBase> BgmFinder(
		TEXT("/Game/TestSFX/Tutorial/BGM_Tutorial_IceCream.BGM_Tutorial_IceCream"));
	if (BgmFinder.Succeeded()) { BgmSound = BgmFinder.Object; }

	static ConstructorHelpers::FObjectFinder<USoundBase> ArmCueFinder(
		TEXT("/Game/TestSFX/Tutorial/SE_Tutorial_ArmCue.SE_Tutorial_ArmCue"));
	if (ArmCueFinder.Succeeded()) { ArmCueSound = ArmCueFinder.Object; }

	static ConstructorHelpers::FObjectFinder<USoundBase> TooSlowFinder(
		TEXT("/Game/TestSFX/Tutorial/SE_Tutorial_TooSlow.SE_Tutorial_TooSlow"));
	if (TooSlowFinder.Succeeded()) { TooSlowSound = TooSlowFinder.Object; }

	static ConstructorHelpers::FObjectFinder<USoundBase> TooFastFinder(
		TEXT("/Game/TestSFX/Tutorial/SE_Tutorial_TooFast.SE_Tutorial_TooFast"));
	if (TooFastFinder.Succeeded()) { TooFastSound = TooFastFinder.Object; }

	static ConstructorHelpers::FObjectFinder<USoundBase> PassedFinder(
		TEXT("/Game/TestSFX/Tutorial/SE_Tutorial_Passed.SE_Tutorial_Passed"));
	if (PassedFinder.Succeeded()) { PassedSound = PassedFinder.Object; }

	// --- 世界空間パネル（GameMode 自身を配置基準にする。プレイヤーは所有しない） ---
	PanelRoot = CreateDefaultSubobject<USceneComponent>(TEXT("TutorialPanelRoot"));
	SetRootComponent(PanelRoot);

	TutorialPanel = CreateDefaultSubobject<UWidgetComponent>(TEXT("TutorialPanel"));
	TutorialPanel->SetupAttachment(PanelRoot);
	TutorialPanel->SetWidgetSpace(EWidgetSpace::World);
	TutorialPanel->SetDrawSize(PanelDrawSize);
	TutorialPanel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TutorialPanel->SetWindowFocusable(false);

	// パネルの中身はネイティブのチュートリアル Widget（子 Blueprint で差し替えられる）
	PanelWidgetClass = UFishingTutorialPanelWidget::StaticClass();
}

void AFishingTutorialGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// TutorialDesktop の値を 3 値で覚えるだけ（1=デスクトップ強制／0=実機強制／その他=自動判定）
	const FString DesktopOption = UGameplayStatics::ParseOption(Options, TEXT("TutorialDesktop"));
	if (DesktopOption.Equals(TEXT("1"), ESearchCase::IgnoreCase))
	{
		ModePreference = ETutorialModePreference::ForceDesktop;
	}
	else if (DesktopOption.Equals(TEXT("0"), ESearchCase::IgnoreCase))
	{
		ModePreference = ETutorialModePreference::ForceDevice;
	}
	else
	{
		ModePreference = ETutorialModePreference::Auto;
	}
	bDesktopInput = (ModePreference == ETutorialModePreference::ForceDesktop);
}

bool AFishingTutorialGameMode::IsTutorialWorld(const UWorld* InWorld)
{
	// GameMode の型そのもので判定する（レベル名や URL オプションには依存しない）
	return InWorld && InWorld->GetAuthGameMode<AFishingTutorialGameMode>() != nullptr;
}

void AFishingTutorialGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Phase == ETutorialPhase::WaitingPawn)
	{
		TryBindTutorial();
		return;
	}
	if (Phase == ETutorialPhase::BindingFailed || !bBound)
	{
		return;
	}

	// BGM の一時下げの復帰（短音を鳴らした直後に下げ、ここで戻す）
	if (BgmDuckRemainingSeconds > 0.0f && BgmComponent)
	{
		BgmDuckRemainingSeconds -= DeltaSeconds;
		if (BgmDuckRemainingSeconds <= 0.0f)
		{
			BgmDuckRemainingSeconds = 0.0f;
			BgmComponent->SetVolumeMultiplier(BgmVolumeMultiplier);
		}
	}

	switch (Phase)
	{
	case ETutorialPhase::SegmentIntro:
		UpdateSegmentIntro(DeltaSeconds);
		break;

	case ETutorialPhase::SegmentPractice:
		UpdateSegmentPractice(DeltaSeconds);
		break;

	case ETutorialPhase::SegmentPassed:
		UpdateSegmentPassed(DeltaSeconds);
		break;

	default:
		break;
	}

	// パネルの動き（カードの出現・円点の散開）はここで毎フレーム進める。
	// 世界空間 Widget の Slate 側 Tick は描画されない間は止まるため、進行条件をそこに置かない
	if (PanelWidget)
	{
		PanelWidget->AdvanceAnimation(DeltaSeconds);
	}
}

void AFishingTutorialGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindAll();
	ReleaseRestartInput();

	// パネルの後始末（Widget を外して参照を切る。所有 Player より先に残さない）
	// レベル側のパネル Actor に載せたときはそちらから外す（Actor 自体はレベルのものなので残す）
	if (LevelPanelActorRef)
	{
		LevelPanelActorRef->SetTutorialWidget(nullptr);
		LevelPanelActorRef = nullptr;
	}
	if (TutorialPanel)
	{
		TutorialPanel->SetWidget(nullptr);
	}
	PanelWidget = nullptr;

	// 練習用に保持していたアクティブ状態を空に戻す（購読解除後でも安全な切替）
	if (StateManagerRef)
	{
		StateManagerRef->ChangeState(nullptr);
	}

	ShutdownAudio(true);

	Super::EndPlay(EndPlayReason);
}

void AFishingTutorialGameMode::TryBindTutorial()
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	const APawn* FormalPawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	if (!FormalPawn)
	{
		return;
	}

	// --- 必要なコンポーネントをすべて発見できたか（1 つでも欠けたら診断 1 回で停止する） ---
	StateManagerRef = FormalPawn->FindComponentByClass<UFishingStateManagerComponent>();
	DetectorRef = FormalPawn->FindComponentByClass<UHandHeightDetectorComponent>();
	ReadyRef = FormalPawn->FindComponentByClass<UFishingReadyStateComponent>();
	HandUpDownRef = FormalPawn->FindComponentByClass<UFishingStateHandUpDown>();
	ReelRef = FormalPawn->FindComponentByClass<UFishingReelStateComponent>();
	CatchingRef = FormalPawn->FindComponentByClass<UFishingCatchingStateComponent>();
	ArmBridgeRef = FormalPawn->FindComponentByClass<UArmTrackerBridgeComponent>();
	BikeBridgeRef = FormalPawn->FindComponentByClass<UBicycleBridgeComponent>();

	const bool bAllValid = StateManagerRef && DetectorRef && ReadyRef && HandUpDownRef
		&& ReelRef && CatchingRef && ArmBridgeRef && BikeBridgeRef;
	if (!bAllValid)
	{
		if (!bDiagnosisLogged)
		{
			bDiagnosisLogged = true;
			UE_LOG(LogFishing, Error, TEXT("[Tutorial] 正式 Pawn のコンポーネントが不足しているためチュートリアルを開始できません: StateManager=%d Detector=%d Ready=%d HandUpDown=%d Reel=%d Catching=%d ArmBridge=%d BikeBridge=%d"),
				StateManagerRef ? 1 : 0, DetectorRef ? 1 : 0, ReadyRef ? 1 : 0, HandUpDownRef ? 1 : 0,
				ReelRef ? 1 : 0, CatchingRef ? 1 : 0, ArmBridgeRef ? 1 : 0, BikeBridgeRef ? 1 : 0);
			Phase = ETutorialPhase::BindingFailed;
		}
		return;
	}

	bBound = true;
	BindStateDelegates();

	// 入力モードをここで 1 回だけ確定する（パネルの文案・橋渡しの停止・監視の分岐はすべてこの結果に従う）
	ResolveInputMode();

	if (IsDeviceMode())
	{
		// 実機モード: 正式の経路をそのまま使う（腕は橋渡し→センサ注入、自転車は橋渡し→完走周期イベント）
		UE_LOG(LogFishing, Display, TEXT("[Tutorial] 実機モードで開始します（腕=実サンプル／自転車=完走周期イベント経路）"));
	}
	else
	{
		// デスクトップ練習: 両橋渡しを停止し、マウス（BP_XRPawn 側の既定経路）とホイール入力に寄せる
		ArmBridgeRef->SetComponentTickEnabled(false);
		BikeBridgeRef->SetComponentTickEnabled(false);
		// 停止直前のフレームで外部デバイスのデータがセンサへ注入済みの場合があるため、外部データモードを
		// 解除して HandRef ベースへ戻す（残留した外部デバイスの値がマウス入力を上書きし続けるのを防ぐ）
		DetectorRef->ClearExternalHandData();
		UE_LOG(LogFishing, Display, TEXT("[Tutorial] デスクトップ練習モードで開始します（外部デバイスの橋渡し 2 本を停止）"));
	}

	SetupPanel(PlayerController);
	SetupRestartInput(PlayerController);
	SetupAudio();
	BeginIntro(ETutorialSegment::Ready);

	UE_LOG(LogFishing, Display, TEXT("[Tutorial] 正式 Pawn との束縛を完了しました: %s"), *FormalPawn->GetName());
}

void AFishingTutorialGameMode::BindStateDelegates()
{
	if (ReadyRef)
	{
		ReadyRef->OnFishingStateCompleted.AddUniqueDynamic(this, &AFishingTutorialGameMode::HandleReadyCompleted);
	}
	if (HandUpDownRef)
	{
		HandUpDownRef->OnFishingStateCompleted.AddUniqueDynamic(this, &AFishingTutorialGameMode::HandleHandUpDownCompleted);
	}
	if (ReelRef)
	{
		ReelRef->OnFishingStateCompleted.AddUniqueDynamic(this, &AFishingTutorialGameMode::HandleReelCompleted);
		ReelRef->OnRPMCalculated.AddUniqueDynamic(this, &AFishingTutorialGameMode::HandleReelRPM);
	}
	if (CatchingRef)
	{
		CatchingRef->OnFishingStateCompleted.AddUniqueDynamic(this, &AFishingTutorialGameMode::HandleCatchingCompleted);
	}
}

void AFishingTutorialGameMode::UnbindAll()
{
	if (ReadyRef)
	{
		ReadyRef->OnFishingStateCompleted.RemoveDynamic(this, &AFishingTutorialGameMode::HandleReadyCompleted);
	}
	if (HandUpDownRef)
	{
		HandUpDownRef->OnFishingStateCompleted.RemoveDynamic(this, &AFishingTutorialGameMode::HandleHandUpDownCompleted);
	}
	if (ReelRef)
	{
		ReelRef->OnFishingStateCompleted.RemoveDynamic(this, &AFishingTutorialGameMode::HandleReelCompleted);
		ReelRef->OnRPMCalculated.RemoveDynamic(this, &AFishingTutorialGameMode::HandleReelRPM);
	}
	if (CatchingRef)
	{
		CatchingRef->OnFishingStateCompleted.RemoveDynamic(this, &AFishingTutorialGameMode::HandleCatchingCompleted);
	}
	bBound = false;
}

bool AFishingTutorialGameMode::IsDeviceMode() const
{
	return !bDesktopInput;
}

void AFishingTutorialGameMode::ResolveInputMode()
{
	// --- 1. URL の明示指定を最優先する ---
	switch (ModePreference)
	{
	case ETutorialModePreference::ForceDesktop:
		bDesktopInput = true;
		UE_LOG(LogFishing, Display, TEXT("[Tutorial] 入力モード確定: デスクトップ（根拠: URL TutorialDesktop=1）"));
		return;
	case ETutorialModePreference::ForceDevice:
		bDesktopInput = false;
		UE_LOG(LogFishing, Display, TEXT("[Tutorial] 入力モード確定: 実機（根拠: URL TutorialDesktop=0）"));
		return;
	case ETutorialModePreference::Auto:
	default:
		break;
	}

	// --- 2. 自動判定: このゲームビューが実際に立体描画している、または有線デバイスの実握手
	//     （模擬モードは除外）が既に成立しているときだけ実機モード。通常エディタの
	//     Selected Viewport Play（No HMD・未接続）ではデスクトップ練習へ寄せる
	const FViewport* RenderViewport = nullptr;
	if (const UGameViewportClient* ViewportClient = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		RenderViewport = ViewportClient->Viewport;
	}
	// ビューポート実体が無いときは nullptr を渡さない（引数既定の挙動で他のビューポートの
	// 立体状態を借りて誤判定する恐れがあるため、無い場合は立体描画なしとして扱う）
	const bool bStereoRender = RenderViewport && GEngine && GEngine->IsStereoscopic3D(RenderViewport);

	UFishingWiredDeviceSubsystem* DeviceSubsystem = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UFishingWiredDeviceSubsystem>()
		: nullptr;
	const bool bWiredHandshake = DeviceSubsystem
		&& DeviceSubsystem->IsConnected()
		&& !DeviceSubsystem->IsSimulatorMode();

	// --- 3. 最終確定と根拠の記録（確定後の環境変化には追従しない。途中の切断は監視で扱う） ---
	bDesktopInput = !(bStereoRender || bWiredHandshake);
	UE_LOG(LogFishing, Display, TEXT("[Tutorial] 入力モード確定: %s（根拠: URL 未指定=自動判定／立体描画=%d／有線実接続=%d）"),
		bDesktopInput ? TEXT("デスクトップ") : TEXT("実機"),
		bStereoRender ? 1 : 0,
		bWiredHandshake ? 1 : 0);
}

// ==================== 段の進行 ====================

void AFishingTutorialGameMode::BeginIntro(ETutorialSegment InSegment)
{
	Segment = InSegment;
	Phase = ETutorialPhase::SegmentIntro;
	PhaseElapsedSeconds = 0.0f;

	// 見本の間はどの実ステートも動かさない（画面の見本だけを見せる）
	if (StateManagerRef)
	{
		StateManagerRef->ChangeState(nullptr);
	}

	ResetDemoState();

	if (PanelWidget)
	{
		// 段の切替ではペダル機体の回転表示を必ず止めておく（リール段はこの直後に見本の入力が再び流れる）
		PanelWidget->ResetPedalRotation();

		// 矢印バッジの軽押しも段の切替で止めておく（見本と練習で同じバッジを使うため）
		ClearGuideLag();

		// 右肩のモードバッジは見本モードで出す（練習の開始で練習バッジへ切り替わり、通過で隠れる）
		PanelWidget->SetModeBadge(true, true, Texts.DemoBadge);

		PanelWidget->SetStageTitle(ResolveSegmentTitle(Texts, InSegment));

		// 中央の図は段ごとに 1 つ。見本と練習で同じ図を共用する
		const bool bReelSegment = (InSegment == ETutorialSegment::Reel);
		PanelWidget->ShowGaugeStage(bReelSegment);
		PanelWidget->ShowArmStage(!bReelSegment);
		PanelWidget->SetEndMarkers(InSegment == ETutorialSegment::HandUpDown);
		switch (InSegment)
		{
		case ETutorialSegment::Ready:
			// 線は正式の Ready 閾値の高さに引く
			PanelWidget->SetTargetLine(true, ReadReadyRequiredDownPercent());
			break;
		case ETutorialSegment::Catching:
			// 線は正式のつりあげ閾値（頭上の距離）の高さに引く
			PanelWidget->SetTargetLine(true, ResolveCatchingTargetPercent());
			break;
		default:
			PanelWidget->SetTargetLine(false, 0.0f);
			break;
		}

		if (bReelSegment)
		{
			PanelWidget->SetGaugeLabel(Texts.ReelGaugeLabel);
			PanelWidget->SetStreakDots(0);
		}
	}

	// 「おてほんを みよう」を先にはっきり出してから見本を始める。
	// 見本開始の音は動きが始まる瞬間（UpdateSegmentIntro）に 1 回だけ鳴らす
	PushCard(TEXT("Demo"), Texts.Demo, ResolveSegmentDemoText(Texts, InSegment), ETutorialPromptTone::Neutral);

	UE_LOG(LogFishing, Display, TEXT("[Tutorial] 見本を開始: 段=%s"), SegmentTag(InSegment));
}

void AFishingTutorialGameMode::ResetDemoState()
{
	bDemoFinished = false;
	DemoFinishedAtSeconds = -1.0f;
	bDemoStartCuePlayed = false;
	DemoArmPercent = 0.0f;
	DemoArrowState = EFishArrowState::MovingUp;
	DemoEndCount = 0;
	DemoGaugeRPM = 0.0f;
	bDemoGaugeActive = false;
	DemoGoodCount = 0;

	switch (Segment)
	{
	case ETutorialSegment::Ready:
		// 上端近くから線の下へ下ろす
		DemoArmPercent = 0.9f;
		break;

	case ETutorialSegment::Catching:
		// 線より十分下から線の上へ上げる
		DemoArmPercent = FMath::Clamp(ResolveCatchingTargetPercent() - 0.4f, 0.0f, 1.0f);
		break;

	default:
		break;
	}
}

void AFishingTutorialGameMode::UpdateSegmentIntro(float DeltaSeconds)
{
	PhaseElapsedSeconds += DeltaSeconds;

	// 動きが始まる瞬間に見本開始の音を 1 回だけ鳴らす（カードが出た直後の静止時間の終わり）
	if (!bDemoStartCuePlayed && PhaseElapsedSeconds >= DemoLeadSeconds)
	{
		bDemoStartCuePlayed = true;
		PlayCue(ArmCueSound, true, ArmCueVolume);
	}

	AdvanceDemo(DeltaSeconds);

	// 準備の見本: 線の下で保持している間は、練習と同じ式の残り秒を出す（保持の長さ＝正式の待ち時間）
	const float ReadyDwellStart = DemoLeadSeconds + ReadyDemoLowerSeconds;
	if (Segment == ETutorialSegment::Ready && !bDemoFinished && PhaseElapsedSeconds >= ReadyDwellStart && ReadyRef)
	{
		float IgnoredElapsedSeconds = 0.0f;
		float RequiredSeconds = 0.0f;
		ReadyRef->GetWaitProgress(IgnoredElapsedSeconds, RequiredSeconds);
		PushCard(TEXT("DemoHold"), FormatHoldSeconds(RequiredSeconds - (PhaseElapsedSeconds - ReadyDwellStart)),
			ResolveSegmentDemoText(Texts, Segment), ETutorialPromptTone::Good);
	}

	ApplyStageDisplay();

	// 見本が全部終わって、さらに短く静止してから練習へ進む（時間だけでは急かさない）。
	// 段ごとの最短表示秒を満たすまで、最後に到達した姿のまま安定して見せる
	// （リールは適正速度の回転を長めに見せる。2026-12-01 追加）
	const float MinIntroSeconds = (Segment == ETutorialSegment::Reel) ? ReelDemoMinSeconds : DemoMinSeconds;
	if (bDemoFinished && PhaseElapsedSeconds >= FMath::Max(DemoFinishedAtSeconds + DemoTailSeconds, MinIntroSeconds))
	{
		StartPractice();
	}
}

void AFishingTutorialGameMode::AdvanceDemo(float DeltaSeconds)
{
	if (bDemoFinished)
	{
		return;
	}

	const float T = PhaseElapsedSeconds;

	switch (Segment)
	{
	case ETutorialSegment::Ready:
		{
			// 上端近くから線の下へ滑らかに下ろし、正式の待ち時間だけその位置で止まる
			const float LowerStart = DemoLeadSeconds;
			const float LowerEnd = LowerStart + ReadyDemoLowerSeconds;
			const float LowPercent = FMath::Clamp(ReadReadyRequiredDownPercent() * 0.5f, 0.0f, 1.0f);
			float IgnoredElapsedSeconds = 0.0f;
			float RequiredSeconds = 2.0f;
			if (ReadyRef)
			{
				ReadyRef->GetWaitProgress(IgnoredElapsedSeconds, RequiredSeconds);
			}

			if (T < LowerStart)
			{
				DemoArmPercent = 0.9f;
			}
			else if (T < LowerEnd)
			{
				DemoArmPercent = FMath::Lerp(0.9f, LowPercent, SmoothEase((T - LowerStart) / FMath::Max(ReadyDemoLowerSeconds, 0.01f)));
			}
			else
			{
				DemoArmPercent = LowPercent;
				if (T >= LowerEnd + FMath::Max(RequiredSeconds, 0.0f))
				{
					bDemoFinished = true;
					DemoFinishedAtSeconds = T;
				}
			}
			break;
		}

	case ETutorialSegment::HandUpDown:
		{
			if (T < DemoLeadSeconds)
			{
				break;
			}

			// 正式ステートと同じ共用更新で矢印を 1 往復させる（速さ・端の待ち幅も正式の設定値）。
			// 手位置に矢印位置を渡すと端に着いた瞬間に折り返す＝待ち時間のない見本になる
			const float Speed = HandUpDownRef ? FMath::Max(HandUpDownRef->RecommendedSpeed, 0.01f) : 0.2f;
			const float WaitRatio = HandUpDownRef ? HandUpDownRef->ArrowWaitThreshold : 0.2f;
			if (UFishingStateHandUpDown::UpdateArrowGuide(DemoArmPercent, DemoArrowState, 0.0f, 1.0f, Speed, WaitRatio, DemoArmPercent, DeltaSeconds))
			{
				DemoEndCount++;
				if (DemoEndCount >= 2)
				{
					bDemoFinished = true;
					DemoFinishedAtSeconds = T;
				}
			}
			break;
		}

	case ETutorialSegment::Reel:
		{
			// 針を適正区間の中央まで動かし、その区間内で少し揺らしながら必要回数だけ「適正」を作る
			float MinRPM = 0.0f;
			float MaxRPM = 0.0f;
			ResolveReelThresholds(MinRPM, MaxRPM);
			const float SweepStart = DemoLeadSeconds;
			const float SweepEnd = SweepStart + ReelDemoSweepSeconds;

			DemoGaugeRPM = 0.0f;
			bDemoGaugeActive = false;
			DemoGoodCount = 0;
			if (T < SweepStart)
			{
				break;
			}

			bDemoGaugeActive = true;
			if (MaxRPM <= MinRPM)
			{
				// 閾値が取れない場合は針を動かさず時間だけで進める
				DemoGoodCount = FMath::Max(ReelGoodStreakRequired, 1);
				if (T >= SweepEnd + DemoTailSeconds)
				{
					bDemoFinished = true;
					DemoFinishedAtSeconds = T;
				}
				break;
			}

			const float CenterRPM = (MinRPM + MaxRPM) * 0.5f;
			if (T < SweepEnd)
			{
				DemoGaugeRPM = CenterRPM * SmoothEase((T - SweepStart) / FMath::Max(ReelDemoSweepSeconds, 0.01f));
				break;
			}

			// 最初の達成（針が適正に着いた）以降は、周期ごとに「適正の下端へ沈めて（判定は適正のまま）戻す」
			const int32 HitCount = FMath::Max(ReelGoodStreakRequired, 1);
			const float LowRPM = MinRPM + (MaxRPM - MinRPM) * 0.2f;
			const float SinceSweep = T - SweepEnd;
			if (SinceSweep >= static_cast<float>(HitCount - 1) * (ReelDemoDipSeconds + ReelDemoHoldSeconds) + DemoTailSeconds)
			{
				bDemoFinished = true;
				DemoFinishedAtSeconds = T;
				DemoGaugeRPM = CenterRPM;
				DemoGoodCount = HitCount;
				break;
			}

			DemoGaugeRPM = CenterRPM;
			DemoGoodCount = 1;
			float FromRPM = CenterRPM;
			float ToRPM = LowRPM;
			float CursorSeconds = 0.0f;
			for (int32 Index = 0; Index < HitCount - 1; ++Index)
			{
				const float DipEnd = CursorSeconds + ReelDemoDipSeconds;
				const float HoldEnd = DipEnd + ReelDemoHoldSeconds;
				if (SinceSweep < DipEnd)
				{
					DemoGaugeRPM = FMath::Lerp(FromRPM, ToRPM, SmoothEase((SinceSweep - CursorSeconds) / FMath::Max(ReelDemoDipSeconds, 0.01f)));
					break;
				}
				DemoGaugeRPM = ToRPM;
				DemoGoodCount = Index + 2;
				if (SinceSweep < HoldEnd)
				{
					break;
				}
				CursorSeconds = HoldEnd;
				const float SwapRPM = FromRPM;
				FromRPM = ToRPM;
				ToRPM = SwapRPM;
			}
			break;
		}

	case ETutorialSegment::Catching:
		{
			// 線より十分下から線の上へ滑らかに上げる
			const float TargetPercent = ResolveCatchingTargetPercent();
			const float StartPercent = FMath::Clamp(TargetPercent - 0.4f, 0.0f, 1.0f);
			const float EndPercent = FMath::Clamp(TargetPercent + 0.06f, 0.0f, 1.0f);
			const float RaiseStart = DemoLeadSeconds;
			const float RaiseEnd = RaiseStart + CatchingDemoRaiseSeconds;

			if (T < RaiseStart)
			{
				DemoArmPercent = StartPercent;
			}
			else if (T < RaiseEnd)
			{
				DemoArmPercent = FMath::Lerp(StartPercent, EndPercent, SmoothEase((T - RaiseStart) / FMath::Max(CatchingDemoRaiseSeconds, 0.01f)));
			}
			else
			{
				DemoArmPercent = EndPercent;
				if (T >= RaiseEnd + DemoTailSeconds)
				{
					bDemoFinished = true;
					DemoFinishedAtSeconds = T;
				}
			}
			break;
		}

	default:
		bDemoFinished = true;
		DemoFinishedAtSeconds = T;
		break;
	}
}

void AFishingTutorialGameMode::ActivateSegmentState()
{
	if (!StateManagerRef)
	{
		return;
	}

	// 段ごとの観察状態を初期化する（練習の開始と黙りのやり直しの共通部）
	bReadyWasHolding = false;
	bTopTurnPassed = false;
	LastObservedArrowState = EFishArrowState::WaitingAtBottom;
	ClearGuideLag();
	ConsecutiveGoodRPM = 0;
	LastObservedReelRPM = 0.0f;
	bHasObservedReelRPM = false;
	ReelClass = ETutorialReelClass::None;
	bReelInputBegun = false;
	bReelReverseActive = false;
	LastReelActivityGameTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	bCatchingLowerPrompted = false;

	switch (Segment)
	{
	case ETutorialSegment::Ready:
		StateManagerRef->ChangeState(ReadyRef);
		break;

	case ETutorialSegment::HandUpDown:
		// 練習モード: 下端待ちから始め、低品質の失敗は発動しない（矯正はチュートリアル側の提示で行う）
		HandUpDownRef->SetTutorialGuideHeld(false);
		HandUpDownRef->SetTutorialPractice(true);
		StateManagerRef->ChangeState(HandUpDownRef);
		break;

	case ETutorialSegment::Reel:
		// 練習モード: 時間完了だけを止め、回転・RPM 通知・速度判定は本編どおり
		ReelRef->SetTutorialPractice(true);
		StateManagerRef->ChangeState(ReelRef);
		if (PanelWidget)
		{
			// 針は実 RPM に追従させ、前回の値を引き継がない（測定基線のリセット）
			PanelWidget->UseRealGaugeInput();
			PanelWidget->ResetGaugeNeedle();
			PanelWidget->SetStreakDots(0);
		}
		break;

	case ETutorialSegment::Catching:
		// 練習モード: いったん目標より下へ下ろしてから上げる方式
		CatchingRef->SetTutorialPractice(true);
		StateManagerRef->ChangeState(CatchingRef);
		break;

	default:
		break;
	}
}

void AFishingTutorialGameMode::StartPractice()
{
	Phase = ETutorialPhase::SegmentPractice;
	PhaseElapsedSeconds = 0.0f;
	bSegmentPassedRequest = false;
	bSegmentPassed = false;
	bNeedRestartPractice = false;
	// 最初の速度適正の音は練習のやり直しでも鳴らし直さない（ここでだけ戻す）
	bFirstGoodCuePlayed = false;
	bReelStoppedPending = false;

	ActivateSegmentState();
	ShowPracticeCard();

	// 右肩のバッジを練習モードへ切り替える（デバイス待機の間も練習バッジを表示し続ける）
	if (PanelWidget)
	{
		PanelWidget->SetModeBadge(true, false, Texts.PracticeBadge);
	}

	UE_LOG(LogFishing, Display, TEXT("[Tutorial] 練習を開始: 段=%s"), SegmentTag(Segment));
}

void AFishingTutorialGameMode::RestartPracticeState()
{
	bNeedRestartPractice = false;
	bSegmentPassedRequest = false;

	// 停止以外のやり直し（正式の失敗）では、直近の速度の矯正提示をやり直しの後まで保つ
	// （「もうすこしはやく」のまま続けてもらうため）。停止とデバイス回復の時は何も残さない
	const ETutorialReelClass SavedReelClass = bReelStoppedPending ? ETutorialReelClass::None : ReelClass;

	// 一度空にしてから同じ段を有効化し直す（各ステートの EnterState で内部状態が初期化される＝測定基線のリセット）
	if (StateManagerRef)
	{
		StateManagerRef->ChangeState(nullptr);
	}
	// ペダル機体の回転表示も基線ごと止める（停止検知・デバイス回復のやり直しでは動きを見せない）
	if (PanelWidget)
	{
		PanelWidget->ResetPedalRotation();
	}
	ActivateSegmentState();
	ReelClass = SavedReelClass;

	UE_LOG(LogFishing, Display, TEXT("[Tutorial] 現在の練習をやり直します（見本は再生しない）: 段=%s"), SegmentTag(Segment));
}

void AFishingTutorialGameMode::UpdateSegmentPractice(float DeltaSeconds)
{
	// --- 1. デバイス監視（実機モードのみ）。切断は保留中の通過より優先する ---
	// 待機の間は提示秒を進めない（復帰後に通常の提示時間を確実に残す。2026-12-01）
	if (IsDeviceMode() && !UpdateDeviceGate())
	{
		ShowDeviceWaitCard();
		ApplyStageDisplay();
		return;
	}

	PhaseElapsedSeconds += DeltaSeconds;

	// --- 2. 黙りのやり直し（正式の失敗・停止・デバイス回復。デリゲートは記録だけしてここで切替える） ---
	if (bNeedRestartPractice)
	{
		RestartPracticeState();
		return;
	}

	// --- 3. 通過要求の消費。「きみの ばん」の提示時間を満たしてから切替える ---
	// （素早く正解したときも要求だけ記録して最低提示を守る。2026-12-01）
	if (bSegmentPassedRequest && !bSegmentPassed && PhaseElapsedSeconds >= PracticeCardHoldSeconds)
	{
		PassSegment();
		return;
	}

	// --- 4. 段ごとの観察（判定は各ステート自身が行い、ここではフラグとカードの指定だけする） ---
	switch (Segment)
	{
	case ETutorialSegment::Ready:
		ObserveReadyPractice();
		break;
	case ETutorialSegment::HandUpDown:
		ObserveHandUpDownPractice();
		break;
	case ETutorialSegment::Reel:
		ObserveReelPractice();
		break;
	case ETutorialSegment::Catching:
		ObserveCatchingPractice();
		break;
	default:
		break;
	}

	// --- 5. 表示の反映 ---
	ApplyStageDisplay();
}

bool AFishingTutorialGameMode::UpdateDeviceGate()
{
	const bool bReelSegment = (Segment == ETutorialSegment::Reel);
	bool& bWaitingFlag = bReelSegment ? bBikeOfflineWaiting : bArmSampleWaiting;

	bool bOnline = false;
	if (bReelSegment)
	{
		// 自転車は握手（接続状態）だけで判定する。静止では運動フレームが来ないのが正常なため、
		// フレームの有無は切断扱いにしない
		UFishingWiredDeviceSubsystem* DeviceSubsystem = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UFishingWiredDeviceSubsystem>()
			: nullptr;
		bOnline = DeviceSubsystem && DeviceSubsystem->IsDeviceConnected(EFishingWiredDeviceType::Bicycle);
	}
	else
	{
		// 腕は橋渡しがこのフレームに注入した実サンプルがあるかで判定する
		double InjectedTimestampSec = 0.0;
		bOnline = ArmBridgeRef && ArmBridgeRef->GetLastInjectedSourceTimestampSec(InjectedTimestampSec);
	}

	if (!bOnline)
	{
		if (!bWaitingFlag)
		{
			bWaitingFlag = true;

			// 切断は保留中の通過より優先する（通過を無効にして状態を止める）
			bSegmentPassedRequest = false;
			bNeedRestartPractice = false;
			// 上下練習の矯正（矢印との位置関係と矢印バッジの軽押し）も待機の間は残さない
			ClearGuideLag();
			// ペダル機体の回転表示も止める（待機を見かけ上動かし続けない）
			if (PanelWidget)
			{
				PanelWidget->ResetPedalRotation();
			}
			if (StateManagerRef)
			{
				StateManagerRef->ChangeState(nullptr);
			}
			UE_LOG(LogFishing, Warning, TEXT("[Tutorial] デバイスが使えないため待機へ切り替えます: 段=%s"), SegmentTag(Segment));
		}
		return false;
	}

	if (bWaitingFlag)
	{
		bWaitingFlag = false;

		// 回復: 現在の練習をやり直す（見本は再生しない）。切断前の速度の分類は持ち越さない
		ReelClass = ETutorialReelClass::None;
		bReelStoppedPending = false;
		bNeedRestartPractice = true;
		UE_LOG(LogFishing, Display, TEXT("[Tutorial] デバイスが回復したため現在の練習をやり直します: 段=%s"), SegmentTag(Segment));
	}
	return true;
}

void AFishingTutorialGameMode::PassSegment()
{
	bSegmentPassed = true;
	bSegmentPassedRequest = false;
	Phase = ETutorialPhase::SegmentPassed;
	PhaseElapsedSeconds = 0.0f;

	// 通過音は他の短音へ割り込んでよい（よろこびの演出として最優先）
	PlayCue(PassedSound, true, PassedCueVolume);
	PushCard(TEXT("Passed"), Texts.Passed, ResolveSegmentNextText(Texts, Segment), ETutorialPromptTone::Good, true);

	// 通過したので上下練習の矯正（矢印バッジの軽押しを含む）はここで必ず消す
	ClearGuideLag();

	// 通過の提示の間はバッジを隠す（次の段の見本で再び出る。完成ページでも隠れたまま）
	if (PanelWidget)
	{
		PanelWidget->HideModeBadge();
	}

	UE_LOG(LogFishing, Display, TEXT("[Tutorial] 段を通過しました: 段=%s"), SegmentTag(Segment));
}

void AFishingTutorialGameMode::UpdateSegmentPassed(float DeltaSeconds)
{
	PhaseElapsedSeconds += DeltaSeconds;

	// 提示の間も図は動かし続ける（矢印は止めてあり、回転計は実 RPM に追従する）
	ApplyStageDisplay();

	if (PhaseElapsedSeconds >= PassedHoldSeconds)
	{
		// 提示が終わってからまとめて状態を空にする（通過確定後の失敗の再放送を無視する止めと対にする）
		if (StateManagerRef)
		{
			StateManagerRef->ChangeState(nullptr);
		}
		if (Segment == ETutorialSegment::Catching)
		{
			CompleteTutorial();
		}
		else
		{
			BeginIntro(static_cast<ETutorialSegment>(static_cast<uint8>(Segment) + 1));
		}
	}
}

void AFishingTutorialGameMode::CompleteTutorial()
{
	Phase = ETutorialPhase::Completed;
	PhaseElapsedSeconds = 0.0f;

	if (PanelWidget)
	{
		// 完成ページ: 中央には上げた腕だけを静かに見せ、目標・案内は消す（ペダル機体の回転も止める）
		PanelWidget->ResetPedalRotation();
		PanelWidget->SetStageTitle(FText::GetEmpty());
		PanelWidget->ShowGaugeStage(false);
		PanelWidget->ShowArmStage(true);
		PanelWidget->SetEndMarkers(false);
		PanelWidget->SetTargetLine(false, 0.0f);
		PanelWidget->SetDirectionArrow(false, true);
		PanelWidget->SetArmDisplay(1.0f, true, 0.0f, false);
		// 完成ページではモードバッジも隠す
		PanelWidget->HideModeBadge();
		PushCard(TEXT("Completed"), Texts.Completed, bDesktopInput ? Texts.ReplayDesktop : Texts.ReplayHeadset, ETutorialPromptTone::Good, true);
	}

	// 完了イベントはこの回で 1 回だけ（同期放送の中ではなく Tick から放送する）
	if (!bCompletionNotified)
	{
		bCompletionNotified = true;
		OnTutorialCompleted.Broadcast();
	}

	UE_LOG(LogFishing, Display, TEXT("[Tutorial] 全段完了（完成ページ）。%s で再練習できます"),
		bDesktopInput ? TEXT("R キー") : TEXT("A ボタン"));
}

void AFishingTutorialGameMode::RestartTutorial()
{
	// 進度と観察状態を全部消す（段の順序は最初からやり直す）
	if (StateManagerRef)
	{
		StateManagerRef->ChangeState(nullptr);
	}
	bSegmentPassed = false;
	bSegmentPassedRequest = false;
	bNeedRestartPractice = false;
	bCompletionNotified = false;
	bArmSampleWaiting = false;
	bBikeOfflineWaiting = false;
	bFirstGoodCuePlayed = false;
	bReelStoppedPending = false;
	bReadyWasHolding = false;
	bTopTurnPassed = false;
	ConsecutiveGoodRPM = 0;
	ReelClass = ETutorialReelClass::None;
	ClearGuideLag();
	LastCueStartPlatformSec = -1.0e9;

	// 音も最初へ戻す（BGM を止めて鳴らし直す。短音は停止だけ）
	ShutdownAudio(true);
	SetupAudio();

	BeginIntro(ETutorialSegment::Ready);

	UE_LOG(LogFishing, Display, TEXT("[Tutorial] 再練習を開始しました"));
}

// ==================== 段ごとの観察（フラグとカードの指定だけ。切替は行わない） ====================

void AFishingTutorialGameMode::ObserveReadyPractice()
{
	if (!ReadyRef)
	{
		return;
	}

	// 正式の計時をそのまま読む（手が上がると正式側が 0 へ戻す＝残り秒も最初からやり直しになる）
	float ElapsedSeconds = 0.0f;
	float RequiredSeconds = 0.0f;
	ReadyRef->GetWaitProgress(ElapsedSeconds, RequiredSeconds);

	const bool bHolding = ElapsedSeconds > 0.0f;
	if (PhaseElapsedSeconds >= PracticeCardHoldSeconds)
	{
		const FText PracticeText = ResolvePracticeText();
		if (bHolding)
		{
			PushCard(TEXT("ReadyHold"), FormatHoldSeconds(RequiredSeconds - ElapsedSeconds), PracticeText, ETutorialPromptTone::Good);
		}
		else if (bReadyWasHolding)
		{
			// 保持の途中で手が上がった: 正式の計時がリセットされたのでやり直しを促す
			PushCard(TEXT("ReadyHoldInterrupted"), Texts.ReadyHoldInterrupted, PracticeText, ETutorialPromptTone::Nudge);
		}
	}
	bReadyWasHolding = bHolding;
}

void AFishingTutorialGameMode::ObserveHandUpDownPractice()
{
	if (!HandUpDownRef)
	{
		return;
	}

	const EFishArrowState NowArrowState = HandUpDownRef->ArrowState;
	const float ArrowPosition = HandUpDownRef->ArrowPosition;
	float HandPercent = 0.0f;
	const bool bHandValid = ReadHandPercent(DetectorRef, HandPercent);

	// 実矢印の折り返しを観察する（上端折り返し→下端到達で 1 往復＝通過）
	if (NowArrowState != LastObservedArrowState)
	{
		if (LastObservedArrowState == EFishArrowState::WaitingAtTop && NowArrowState == EFishArrowState::MovingDown)
		{
			bTopTurnPassed = true;
		}
		else if (LastObservedArrowState == EFishArrowState::WaitingAtBottom && NowArrowState == EFishArrowState::MovingUp && bTopTurnPassed)
		{
			// 上端を折り返して下端の目盛りまで戻った＝1 往復。矢印が再び動き出さないように案内を止める
			HandUpDownRef->SetTutorialGuideHeld(true);
			bSegmentPassedRequest = true;
			UE_LOG(LogFishing, Display, TEXT("[Tutorial] 上下運動の 1 往復を確認しました"));
		}
		LastObservedArrowState = NowArrowState;
	}

	// --- 位置関係（遅れ・先行）の更新。練習の最初から即時に判定する ---
	// 通過が決まった後とサンプルが途切れた間は位置の差を判定できないため、古い矯正（カードと軽押し）を払う
	const bool bWasCorrecting = (GuideLag != ETutorialGuideLag::None);
	if (bSegmentPassedRequest || !bHandValid)
	{
		ClearGuideLag();
	}
	else
	{
		UpdateGuideLag(NowArrowState, ArrowPosition, HandPercent);
	}

	// --- 通過が決まったら矯正は残さない（矢印は止まっているため位置の差はもう意味を持たない）。
	//     矯正のカードが出ていたときだけ練習開始のカードへ戻す（直後に「できた」へ切替わる） ---
	if (bSegmentPassedRequest)
	{
		if (bWasCorrecting)
		{
			PushCard(TEXT("Practice"), Texts.Practice, ResolvePracticeText(), ETutorialPromptTone::Practice);
		}
		return;
	}

	// --- 練習の最初の提示時間は「きみの ばん」を保ち、矯正のカードだけを即時に差し挟む ---
	// （通過の切替は今までどおり PracticeCardHoldSeconds を満たしてから UpdateSegmentPractice で行う）
	if (PhaseElapsedSeconds < PracticeCardHoldSeconds)
	{
		if (GuideLag != ETutorialGuideLag::None)
		{
			PushHandUpDownCorrectionCard();
		}
		else
		{
			// 矯正が払われたら練習開始のカードへ戻す（すでに同じカードの間は何も起こらない。円点の散開は再生しない）
			PushCard(TEXT("Practice"), Texts.Practice, ResolvePracticeText(), ETutorialPromptTone::Practice);
		}
		return;
	}

	const FText PracticeText = ResolvePracticeText();
	const bool bMoving = (NowArrowState == EFishArrowState::MovingUp || NowArrowState == EFishArrowState::MovingDown);
	if (!bMoving)
	{
		// 端で待っている間は矢印が止まっているので、まず端の目盛りまで手を運ぶことを伝える
		if (NowArrowState == EFishArrowState::WaitingAtTop)
		{
			PushCard(TEXT("HandUpDownUpperTarget"), Texts.HandUpDownUpperTarget, PracticeText, ETutorialPromptTone::Nudge);
		}
		else if (bTopTurnPassed)
		{
			PushCard(TEXT("HandUpDownLowerTarget"), Texts.HandUpDownLowerTarget, PracticeText, ETutorialPromptTone::Nudge);
		}
		else
		{
			PushCard(TEXT("HandUpDownStartLow"), Texts.HandUpDownStartLow, PracticeText, ETutorialPromptTone::Nudge);
		}
		return;
	}

	// 移動中は矢印との位置関係を先に見る（遅れ・先行の矯正が通常の案内より優先）
	switch (GuideLag)
	{
	case ETutorialGuideLag::Behind:
	case ETutorialGuideLag::Ahead:
		PushHandUpDownCorrectionCard();
		break;

	case ETutorialGuideLag::None:
	default:
		if (NowArrowState == EFishArrowState::MovingUp)
		{
			PushCard(TEXT("HandUpDownRise"), Texts.HandUpDownRise, PracticeText, ETutorialPromptTone::Neutral);
		}
		else
		{
			PushCard(TEXT("HandUpDownLower"), Texts.HandUpDownLower, PracticeText, ETutorialPromptTone::Neutral);
		}
		break;
	}
}

void AFishingTutorialGameMode::ClearGuideLag()
{
	// 矢印との位置関係をなしに戻し、パネルの矢印バッジを軽押しの途中でもすぐ元位置へ戻す
	GuideLag = ETutorialGuideLag::None;
	if (PanelWidget)
	{
		PanelWidget->CancelGuideNudge();
	}
}

void AFishingTutorialGameMode::PushHandUpDownCorrectionCard()
{
	// 遅れ・先行でカードの識別子を分ける（入れ替わったときは出現アニメを最初から再生する）。
	// 見出しは「はせんに あわせよう」で共用し、説明文で速さの方向を伝える
	const bool bBehind = (GuideLag == ETutorialGuideLag::Behind);
	PushCard(bBehind ? TEXT("HandUpDownBehind") : TEXT("HandUpDownAhead"),
		Texts.HandUpDownMatchGuide,
		bBehind ? Texts.HandUpDownBehindGuide : Texts.HandUpDownAheadOfGuide,
		bBehind ? ETutorialPromptTone::Nudge : ETutorialPromptTone::Warn);
}

void AFishingTutorialGameMode::UpdateGuideLag(EFishArrowState InArrowState, float InArrowPosition, float InHandPercent)
{
	const bool bMoving = (InArrowState == EFishArrowState::MovingUp || InArrowState == EFishArrowState::MovingDown);
	if (!bMoving)
	{
		// 待ち状態では位置の差は意味を持たない（矢印が止まっているため）。矯正と軽押しを残さない
		ClearGuideLag();
		return;
	}

	// 符号付きの差: 正=矢印より先へ行っている、負=矢印に遅れている
	const float SignedGap = (InArrowState == EFishArrowState::MovingUp)
		? (InHandPercent - InArrowPosition)
		: (InArrowPosition - InHandPercent);
	const float EnterThreshold = GuideLagThreshold;
	const float ExitThreshold = GuideLagThreshold * 0.5f;

	// 入りは広い境界・戻りは狭い境界で判定する（境界付近で提示が往復するのを防ぐ）
	ETutorialGuideLag NewLag = GuideLag;
	switch (GuideLag)
	{
	case ETutorialGuideLag::Behind:
		if (SignedGap > EnterThreshold)
		{
			NewLag = ETutorialGuideLag::Ahead;
		}
		else if (SignedGap > -ExitThreshold)
		{
			NewLag = ETutorialGuideLag::None;
		}
		break;

	case ETutorialGuideLag::Ahead:
		if (SignedGap < -EnterThreshold)
		{
			NewLag = ETutorialGuideLag::Behind;
		}
		else if (SignedGap < ExitThreshold)
		{
			NewLag = ETutorialGuideLag::None;
		}
		break;

	case ETutorialGuideLag::None:
	default:
		if (SignedGap < -EnterThreshold)
		{
			NewLag = ETutorialGuideLag::Behind;
		}
		else if (SignedGap > EnterThreshold)
		{
			NewLag = ETutorialGuideLag::Ahead;
		}
		break;
	}

	// 状態が変わった瞬間だけ矯正音と矢印バッジの軽押しを出す（最小間隔は PlayCue 側で持つ）。
	// 同じ状態が続いている間は何もしない（持続的なずれで繰り返さない）
	if (NewLag == GuideLag)
	{
		return;
	}

	if (NewLag == ETutorialGuideLag::None)
	{
		// 揃った: 軽押しを止めて元位置へ戻す
		ClearGuideLag();
		return;
	}

	// 遅れ・先行へ入った（または入れ替わった）瞬間に 1 回だけ鳴らし、案内（矢印）の動く向きへ軽く押す
	PlayCue(NewLag == ETutorialGuideLag::Behind ? TooSlowSound : TooFastSound, false, CorrectionCueVolume);
	GuideLag = NewLag;
	if (PanelWidget)
	{
		PanelWidget->PlayGuideNudge(InArrowState == EFishArrowState::MovingUp);
	}
}

void AFishingTutorialGameMode::ObserveReelPractice()
{
	if (!ReelRef || !GetWorld())
	{
		return;
	}

	const double NowGameTime = GetWorld()->GetTimeSeconds();

	// --- 入力の有無と活動時刻（実入力の時刻を正式ステートから読む。ノット／周期の単位で追従する） ---
	const double LastInputGameTime = ReelRef->GetLastInputGameTime();
	if (LastInputGameTime > 0.0)
	{
		bReelInputBegun = true;
		LastReelActivityGameTime = FMath::Max(LastReelActivityGameTime, LastInputGameTime);
		if (bReelStoppedPending)
		{
			bReelStoppedPending = false;
		}
	}

	// --- 実機: 運動フレームが新しい間だけ方向を見る（静止で古くなった方向は使わない） ---
	//     自転車のイベント列は橋渡しの消費対象のため取り出さない。状態は複写 API で読むだけ
	bReelReverseActive = false;
	if (IsDeviceMode())
	{
		UFishingWiredDeviceSubsystem* DeviceSubsystem = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UFishingWiredDeviceSubsystem>()
			: nullptr;
		const FBicycleMotionSample Motion = DeviceSubsystem
			? DeviceSubsystem->GetLatestBicycleMotion()
			: FBicycleMotionSample();
		const bool bSnapshotFresh = Motion.bValid && Motion.AgeSeconds <= BicycleSnapshotFreshSeconds;
		if (bSnapshotFresh)
		{
			// 状態フレームが届いている＝こいでいる（止まっていない）
			LastReelActivityGameTime = NowGameTime;
			bReelReverseActive = (Motion.PhysDir != 0)
				&& !UBicycleBridgeComponent::IsGameForwardEvent(Motion.bDirectionInverted, Motion.PhysDir);
		}
	}

	if (bReelReverseActive)
	{
		// 逆回転は推進しないため連続数をここで消す（デリゲートは飛ばない）
		ConsecutiveGoodRPM = 0;
	}

	// --- 停止の検知: 入力が始まった後、一定時間どの入力も無い → 連続数を消して基線をやり直す ---
	if (bReelInputBegun && !bReelStoppedPending && !bReelReverseActive
		&& (NowGameTime - LastReelActivityGameTime) >= ReelStopPromptDelaySeconds)
	{
		bReelStoppedPending = true;
		ConsecutiveGoodRPM = 0;
		// 次のフレームで黙ってやり直す（画面は練習のまま残す）
		bNeedRestartPractice = true;
		UE_LOG(LogFishing, Display, TEXT("[Tutorial] 回転入力が止まったため測定基線をやり直します"));
	}

	// --- カードの決定（1 箇所で優先順を付けて決める。デリゲート側はカードを書かない） ---
	if (PhaseElapsedSeconds < PracticeCardHoldSeconds)
	{
		return;
	}

	const FText PracticeText = ResolvePracticeText();
	if (bReelReverseActive)
	{
		PushCard(TEXT("ReelReverse"), Texts.ReelReverse, PracticeText, ETutorialPromptTone::Warn);
		return;
	}

	// 速度の矯正は次の読みが来るまで保持する（読み替えでは出現アニメを再生しない）
	switch (ReelClass)
	{
	case ETutorialReelClass::TooSlow:
		PushCard(TEXT("ReelTooSlow"), Texts.ReelTooSlow, PracticeText, ETutorialPromptTone::Nudge);
		return;

	case ETutorialReelClass::TooFast:
		PushCard(TEXT("ReelTooFast"), Texts.ReelTooFast, PracticeText, ETutorialPromptTone::Warn);
		return;

	default:
		break;
	}

	if (bReelStoppedPending)
	{
		PushCard(TEXT("ReelStopped"), Texts.ReelStopped, PracticeText, ETutorialPromptTone::Nudge);
		return;
	}

	if (ConsecutiveGoodRPM >= 1)
	{
		PushCard(TEXT("ReelKeepSpeed"), Texts.ReelKeepSpeedTitle, Texts.ReelKeepSpeed, ETutorialPromptTone::Good);
		return;
	}

	if (bReelInputBegun)
	{
		// 入力が始まったがまだ判定読みが無い＝最初の 1 回転を測っている
		PushCard(TEXT("ReelMeasuring"), Texts.ReelMeasuring, PracticeText, ETutorialPromptTone::Neutral);
		return;
	}

	// 実機は静止中に運動フレームが来ないのが正常なため、未入力は「こぎ初め」の促しとして出す
	if (PhaseElapsedSeconds >= ReelStartPromptDelaySeconds)
	{
		PushCard(TEXT("ReelStart"), Texts.ReelStart, PracticeText, ETutorialPromptTone::Nudge);
	}
}

void AFishingTutorialGameMode::UpdatePedalTrainerInput()
{
	if (!PanelWidget || !ReelRef || !GetWorld())
	{
		return;
	}
	const double NowGameTime = GetWorld()->GetTimeSeconds();

	// デバイス待機・停止基線のやり直し・練習フェーズ以外では回転を見せない。
	// ApplyStageDisplay はデバイス待機や通過提示（SegmentPassed）の間からも呼ぶため、
	// ここで先に門を閉じてから戻る（旧い運動複写を引っ張り直して動かし続けない・2026-12-01 修正）
	if (bBikeOfflineWaiting || bReelStoppedPending || Phase != ETutorialPhase::SegmentPractice)
	{
		PanelWidget->SetPedalRotationInput(0.0f, true, false);
		return;
	}

	if (IsDeviceMode())
	{
		// 実機: 運動状態の複写（新鮮な間だけ）で速度と方向を出す。
		// ObserveReelPractice と同じ読み方（複写 API のみ・イベント列は消費しない）。速度は複写自身の Rpm フィールドを使う
		UFishingWiredDeviceSubsystem* DeviceSubsystem = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UFishingWiredDeviceSubsystem>()
			: nullptr;
		const FBicycleMotionSample Motion = DeviceSubsystem
			? DeviceSubsystem->GetLatestBicycleMotion()
			: FBicycleMotionSample();
		const bool bSnapshotFresh = Motion.bValid && Motion.AgeSeconds <= BicycleSnapshotFreshSeconds;
		// 回せるのは「新鮮かつ方向が確定している」複写だけ（Stopped でなく PhysDir が 0 でない）。
		// デコーダが明示する Stopped（RPM=0・PhysDir=0）を代替速度で回し続けない（2026-12-01 修正）
		const bool bRotating = bSnapshotFresh
			&& Motion.Phase != EFishingBicycleMotionPhase::Stopped
			&& Motion.PhysDir != 0;
		if (bRotating)
		{
			const bool bForward = UBicycleBridgeComponent::IsGameForwardEvent(Motion.bDirectionInverted, Motion.PhysDir);
			// 保守の中低速の代替値は「方向ありの測定中」（初回周期の平均間隔が未取得で RPM=0）だけに使う。
			// 測定中以外の零 RPM は停止として減衰させる
			const float DisplayRPM = (Motion.Rpm > 0.0)
				? static_cast<float>(Motion.Rpm)
				: (Motion.Phase == EFishingBicycleMotionPhase::Measuring ? ReelFirstTurnDisplayRPM : 0.0f);
			PanelWidget->SetPedalRotationInput(DisplayRPM, bForward, DisplayRPM > 0.0f);
		}
		else
		{
			// 新鮮でない複写・Stopped・方向未確定はすべて停止として減衰させる
			PanelWidget->SetPedalRotationInput(0.0f, true, false);
		}
	}
	else
	{
		// デスクトップ: 実入力（最後の前方向回転入力の時刻）が新しい間だけ回す。
		// 速度は OnRPMCalculated の直近の読み。最初の 1 回転（読みがまだ無い）は保守の中低速で見せる。
		// ホイール入力は前方向のみのため方向は常に正転
		const double LastInputGameTime = ReelRef->GetLastInputGameTime();
		const bool bInputFresh = LastInputGameTime > 0.0
			&& (NowGameTime - LastInputGameTime) <= static_cast<double>(ReelVisualStopSeconds);
		const float DisplayRPM = bHasObservedReelRPM ? LastObservedReelRPM : ReelFirstTurnDisplayRPM;
		PanelWidget->SetPedalRotationInput(bInputFresh ? DisplayRPM : 0.0f, true, bInputFresh);
	}
}

void AFishingTutorialGameMode::ObserveCatchingPractice()
{
	if (!CatchingRef || PhaseElapsedSeconds < PracticeCardHoldSeconds)
	{
		return;
	}

	if (!CatchingRef->IsTutorialArmed())
	{
		// 目標より上に手がある: いったん線より下へ下ろしてから上げてもらう
		bCatchingLowerPrompted = true;
		PushCard(TEXT("CatchingLowerToStart"), Texts.CatchingLowerToStart, ResolvePracticeText(), ETutorialPromptTone::Nudge);
		return;
	}

	if (bCatchingLowerPrompted)
	{
		// 下ろしが済んだら「きみの ばん」を出し直して上げてもらう
		bCatchingLowerPrompted = false;
		PushCard(TEXT("CatchingRaise"), Texts.Practice, ResolvePracticeText(), ETutorialPromptTone::Practice, true);
	}
}

// ==================== 表示 ====================

void AFishingTutorialGameMode::ApplyStageDisplay()
{
	if (!PanelWidget)
	{
		return;
	}

	const bool bIntro = (Phase == ETutorialPhase::SegmentIntro);

	switch (Segment)
	{
	case ETutorialSegment::Ready:
		{
			// 実線＝手（見本では見本の腕）。破線の見本腕は出さず、目標線（BeginIntro で引いた正式の Ready 閾値の高さ）で示す
			float HandPercent = DemoArmPercent;
			const bool bHandValid = bIntro || ReadHandPercent(DetectorRef, HandPercent);
			const float ThresholdPercent = ReadReadyRequiredDownPercent();
			PanelWidget->SetArmDisplay(HandPercent, bHandValid, 0.0f, false);

			// 下向きの矢印はまだ線より上にいる間だけ出す（線を下回ったら「そのまま」）
			const bool bAboveLine = bIntro ? (PhaseElapsedSeconds < DemoLeadSeconds + ReadyDemoLowerSeconds) : (HandPercent > ThresholdPercent);
			PanelWidget->SetDirectionArrow(bHandValid && bAboveLine, false);
			break;
		}

	case ETutorialSegment::HandUpDown:
		{
			// 破線＝矢印（動く目標）。見本では実線も矢印に重ねて追従させる
			float ArrowPercent = DemoArmPercent;
			float HandPercent = DemoArmPercent;
			EFishArrowState ArrowState = DemoArrowState;
			bool bHandValid = true;
			if (!bIntro && HandUpDownRef)
			{
				ArrowPercent = HandUpDownRef->ArrowPosition;
				ArrowState = HandUpDownRef->ArrowState;
				bHandValid = ReadHandPercent(DetectorRef, HandPercent);
			}
			PanelWidget->SetArmDisplay(HandPercent, bHandValid, ArrowPercent, true);

			// 矢印バッジは「いまどちらへ動けばよいか」: 移動中はその方向、待ち状態はこれから動く方向
			const bool bPointUp = (ArrowState == EFishArrowState::MovingUp || ArrowState == EFishArrowState::WaitingAtTop);
			PanelWidget->SetDirectionArrow(true, bPointUp);
			break;
		}

	case ETutorialSegment::Reel:
		{
			// 帯と針の色は実判定と同じ閾値で描く
			float MinRPM = 0.0f;
			float MaxRPM = 0.0f;
			ResolveReelThresholds(MinRPM, MaxRPM);
			PanelWidget->SetGaugeThresholds(MinRPM, MaxRPM);

			if (bIntro)
			{
				PanelWidget->SetGaugeDisplayValue(DemoGaugeRPM, bDemoGaugeActive);
				PanelWidget->SetStreakDots(DemoGoodCount);
				// 見本: 見本の針の値で正転表示する（見本の静止中は Active=false で停止姿勢のまま）
				PanelWidget->SetPedalRotationInput(DemoGaugeRPM, true, bDemoGaugeActive);
			}
			else
			{
				PanelWidget->SetStreakDots(ConsecutiveGoodRPM);
				// 練習・通過提示中: 実入力の鮮度と直近の読みで回す（純表示）
				UpdatePedalTrainerInput();
			}
			break;
		}

	case ETutorialSegment::Catching:
		{
			// 実線＝手。破線の見本腕は出さず、目標線（BeginIntro で引いた正式のつりあげ閾値の高さ）で示す
			float HandPercent = DemoArmPercent;
			const bool bHandValid = bIntro || ReadHandPercent(DetectorRef, HandPercent);
			PanelWidget->SetArmDisplay(HandPercent, bHandValid, 0.0f, false);

			// 下ろしが済むまでは下向き、済んだら上向き
			const bool bArmed = bIntro || (CatchingRef && CatchingRef->IsTutorialArmed());
			PanelWidget->SetDirectionArrow(true, bArmed);
			break;
		}

	default:
		break;
	}
}

FText AFishingTutorialGameMode::ResolvePracticeText() const
{
	return ResolveSegmentPracticeText(Texts, Segment);
}

FText AFishingTutorialGameMode::FormatHoldSeconds(float InRemainingSeconds) const
{
	// 残り秒は切上げで 1 秒単位（0 秒は出さない）
	FFormatNamedArguments Arguments;
	Arguments.Add(TEXT("Seconds"), FFormatArgumentValue(FMath::Max(1, FMath::CeilToInt32(InRemainingSeconds))));
	return FText::Format(Texts.ReadyHold, Arguments);
}

void AFishingTutorialGameMode::ShowPracticeCard()
{
	PushCard(TEXT("Practice"), Texts.Practice, ResolvePracticeText(), ETutorialPromptTone::Practice, true);
	// 練習開始の音は固定の提示音なので割り込みで鳴らす（矯正音の最小間隔に左右されない）
	PlayCue(ArmCueSound, true, ArmCueVolume);
}

void AFishingTutorialGameMode::ShowDeviceWaitCard()
{
	PushCard(TEXT("DeviceWait"), (Segment == ETutorialSegment::Reel) ? Texts.BicycleDeviceWait : Texts.ArmDeviceWait,
		ResolvePracticeText(), ETutorialPromptTone::Device);
}

void AFishingTutorialGameMode::PushCard(const TCHAR* InCardKey, const FText& InHeadline, const FText& InSubtitle, ETutorialPromptTone InTone, bool bInBurst)
{
	if (PanelWidget)
	{
		PanelWidget->SetPromptCard(FString(InCardKey), InHeadline, InSubtitle, InTone, bInBurst);
	}
}

// ==================== 入力（完成ページの再練習のみ） ====================

void AFishingTutorialGameMode::SetupRestartInput(APlayerController* InPlayerController)
{
	if (!InPlayerController)
	{
		return;
	}
	if (TutorialInputComponent && RestartInputBoundWith.Get() == InPlayerController)
	{
		return;
	}
	ReleaseRestartInput();

	TutorialInputComponent = NewObject<UEnhancedInputComponent>(this, TEXT("TutorialRestartInput"));
	if (!TutorialInputComponent)
	{
		return;
	}
	TutorialInputComponent->RegisterComponent();

	// A ボタン（IA_DebugTitleConfirm）。入力は消費しないので正式 Pawn の処理を妨げない
	if (RestartAction)
	{
		TutorialInputComponent->BindAction(
			RestartAction, ETriggerEvent::Started, this, &AFishingTutorialGameMode::HandleRestartAction)
			.SetShouldConsume(false);
	}

	// キーボード R。共用の入力マッピングは変更しない（UInputComponent の BindKey を明示して呼ぶ）
	FInputKeyBinding& KeyBinding = TutorialInputComponent->UInputComponent::BindKey(
		EKeys::R, IE_Pressed, this, &AFishingTutorialGameMode::HandleRestartKey);
	KeyBinding.bConsumeInput = false;

	InPlayerController->PushInputComponent(TutorialInputComponent);
	RestartInputBoundWith = InPlayerController;
}

void AFishingTutorialGameMode::ReleaseRestartInput()
{
	if (TutorialInputComponent)
	{
		if (APlayerController* PlayerController = RestartInputBoundWith.Get())
		{
			PlayerController->PopInputComponent(TutorialInputComponent);
		}
		TutorialInputComponent->DestroyComponent();
		TutorialInputComponent = nullptr;
	}
	RestartInputBoundWith.Reset();
}

void AFishingTutorialGameMode::HandleRestartAction(const FInputActionInstance& Instance)
{
	// 完成ページのときだけ再練習する（他のフェーズでは何もしない）
	if (Phase == ETutorialPhase::Completed)
	{
		RestartTutorial();
	}
}

void AFishingTutorialGameMode::HandleRestartKey()
{
	if (Phase == ETutorialPhase::Completed)
	{
		RestartTutorial();
	}
}

// ==================== パネル ====================

AFishingTutorialPanelActor* AFishingTutorialGameMode::FindLevelPanelActor(const FVector& InCameraLocation)
{
	// レベルに置かれたパネル Actor を集める（チュートリアル対象 On のものだけ）
	TArray<AFishingTutorialPanelActor*> Candidates;
	for (AFishingTutorialPanelActor* PanelActor : TActorRange<AFishingTutorialPanelActor>(GetWorld()))
	{
		if (PanelActor && PanelActor->IsEnabledForTutorial())
		{
			Candidates.Add(PanelActor);
		}
	}

	if (Candidates.Num() == 0)
	{
		return nullptr;
	}
	if (Candidates.Num() == 1)
	{
		return Candidates[0];
	}

	// 候補が複数：並び順を 1 つの規則で決める（PreferredPanelActorId に一致 → カメラへの距離の厳密な大小 → 名前）。
	// 同じ PanelId が複数あっても距離と名前で一意に決まり、距離の比較に許容誤差を使わない
	const auto IsPreferred = [this](const AFishingTutorialPanelActor& InActor) -> bool
	{
		return PreferredPanelActorId != NAME_None && InActor.GetPanelId() == PreferredPanelActorId;
	};
	Candidates.Sort([&InCameraLocation, &IsPreferred](const AFishingTutorialPanelActor& A, const AFishingTutorialPanelActor& B)
	{
		const bool bPreferredA = IsPreferred(A);
		const bool bPreferredB = IsPreferred(B);
		if (bPreferredA != bPreferredB)
		{
			return bPreferredA;
		}
		const double DistA = FVector::DistSquared(InCameraLocation, A.GetActorLocation());
		const double DistB = FVector::DistSquared(InCameraLocation, B.GetActorLocation());
		if (DistA != DistB)
		{
			return DistA < DistB;
		}
		return A.GetName() < B.GetName();
	});

	// 全候補と選択結果を Warning で 1 回出す
	FString CandidateSummary;
	for (const AFishingTutorialPanelActor* PanelActor : Candidates)
	{
		CandidateSummary += FString::Printf(TEXT(" [%s Id=%s 距離=%.0fcm]"),
			*PanelActor->GetName(), *PanelActor->GetPanelId().ToString(),
			FVector::Dist(InCameraLocation, PanelActor->GetActorLocation()));
	}
	const bool bChosenByPreferredId = IsPreferred(*Candidates[0]);
	UE_LOG(LogFishing, Warning, TEXT("[Tutorial] レベルにパネル Actor が %d 個あります。%s を選びます（%s。規則: PreferredPanelActorId=%s の一致 → カメラへの距離 → 名前）:%s"),
		Candidates.Num(), *Candidates[0]->GetName(),
		bChosenByPreferredId ? TEXT("PreferredPanelActorId が一致") : TEXT("カメラに最も近い"),
		*PreferredPanelActorId.ToString(), *CandidateSummary);

	return Candidates[0];
}

void AFishingTutorialGameMode::SetupPanel(APlayerController* InPlayerController)
{
	if (!InPlayerController || !PanelRoot || !TutorialPanel)
	{
		return;
	}

	// 「初期 yaw で固定」: 所有済み Pawn のカメラ コンポーネントの位置と yaw だけを使い、
	// 以後は頭に追従させない（カメラ コンポーネントが無い場合のみ CameraManager へフォールバック）
	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	bool bCameraResolved = false;
	if (const APawn* FormalPawn = InPlayerController->GetPawn())
	{
		if (const UCameraComponent* PawnCamera = FormalPawn->FindComponentByClass<UCameraComponent>())
		{
			CameraLocation = PawnCamera->GetComponentLocation();
			CameraRotation = PawnCamera->GetComponentRotation();
			bCameraResolved = true;
		}
	}
	if (!bCameraResolved)
	{
		if (const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			CameraManager->GetCameraViewPoint(CameraLocation, CameraRotation);
		}
	}

	// --- レベルに置いたパネル Actor を優先する（Transform・描画寸法・明るさはレベルで編集された値をそのまま使う） ---
	AFishingTutorialPanelActor* LevelPanel = bPreferLevelPanelActor ? FindLevelPanelActor(CameraLocation) : nullptr;

	// Widget は正式 Pawn を所有するローカル PlayerController から生成する（PlayerContext 規約）。
	// 中に埋め込む回転計が所有 PlayerController から正式 Pawn を見えるようになる
	TSubclassOf<UFishingTutorialPanelWidget> WidgetClass =
		PanelWidgetClass.Get() ? PanelWidgetClass.Get() : UFishingTutorialPanelWidget::StaticClass();
	if (LevelPanel && LevelPanel->ShouldUseOwnWidgetClass())
	{
		if (UClass* AuthoredClass = LevelPanel->GetAuthoredWidgetClass())
		{
			if (AuthoredClass->IsChildOf(UFishingTutorialPanelWidget::StaticClass()))
			{
				WidgetClass = AuthoredClass;
			}
			else
			{
				UE_LOG(LogFishing, Warning, TEXT("[Tutorial] パネル Actor %s の Widget クラス %s はチュートリアル パネル Widget ではないため GameMode 側のクラスを使います"),
					*LevelPanel->GetName(), *AuthoredClass->GetPathName());
			}
		}
	}

	PanelWidget = CreateWidget<UFishingTutorialPanelWidget>(InPlayerController, WidgetClass);
	if (!PanelWidget)
	{
		UE_LOG(LogFishing, Warning, TEXT("[Tutorial] チュートリアル パネル Widget の生成に失敗しました"));
		return;
	}

	FVector2D DrawSize = PanelDrawSize;
	if (LevelPanel)
	{
		// レベル側の Actor へ載せる（GameMode 自身のパネルは非表示のまま）
		LevelPanelActorRef = LevelPanel;
		DrawSize = LevelPanel->GetDrawSize();
		LevelPanel->SetTutorialWidget(PanelWidget);
	}
	else
	{
		// --- 従来のカメラ相対配置（レベルにパネル Actor が無いとき） ---
		// AInfo 由来の GameMode Actor は構築時に非表示（SetHidden(true)）のため、
		// 世界空間パネルを描画させるにはここで明示的に表示へ戻す
		SetActorHiddenInGame(false);

		const FRotator YawOnlyRotation(0.0f, CameraRotation.Yaw, 0.0f);
		const FVector PanelLocation = CameraLocation + YawOnlyRotation.Vector() * PanelDistanceAhead;

		// GameMode 側は移動系 Actor API が非公開のため、根コンポーネント経由で配置する。
		// デスクトップ練習モードは拡大率を上げ、垂直オフセットを 0 にしてカメラ高さの中央へ置く。
		// 実機モードは従来どおりの空間寸法とオフセットを使う
		PanelRoot->SetWorldLocationAndRotation(PanelLocation, YawOnlyRotation);
		const float AppliedWorldScale = IsDeviceMode() ? PanelWorldScale : DesktopPanelWorldScale;
		const float AppliedOffsetUp = IsDeviceMode() ? PanelOffsetUp : 0.0f;
		TutorialPanel->SetRelativeLocation(FVector(0.0f, 0.0f, AppliedOffsetUp));
		TutorialPanel->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
		TutorialPanel->SetRelativeScale3D(FVector(AppliedWorldScale));
		TutorialPanel->SetDrawSize(PanelDrawSize);
		// 全面ハイライトの白飛びを抑えるため、パネル全体を色乗算でわずかに暗くする（透過はさせない）
		TutorialPanel->SetTintColorAndOpacity(FLinearColor(PanelBrightnessMultiplier, PanelBrightnessMultiplier, PanelBrightnessMultiplier, 1.0f));
		// 描画されない間も Widget の Tick を止めない（描画寸法が変わったときのレイアウト追従を続けるため）
		TutorialPanel->SetTickWhenOffscreen(true);
		TutorialPanel->SetWidget(PanelWidget);

		UE_LOG(LogFishing, Display, TEXT("[Tutorial] パネルをカメラ相対で配置しました（レベルにパネル Actor が無いため）: 距離=%.0fcm 寸法=%.0fx%.0fpx x%.2f Widget=%s"),
			PanelDistanceAhead, PanelDrawSize.X, PanelDrawSize.Y, AppliedWorldScale, *PanelWidget->GetClass()->GetPathName());
	}

	// 生成直後に描画寸法でレイアウトを決めておく（Slate 側の Tick を待たない）
	PanelWidget->ApplyLayout(DrawSize);

	if (LevelPanel)
	{
		// 倍率はパネル WidgetComponent 側の相対倍率（Actor の Transform は根 SceneComponent の位置・向きのみ）
		UE_LOG(LogFishing, Display, TEXT("[Tutorial] レベル配置のパネル Actor を使いました: %s 位置=%s 寸法=%.0fx%.0fpx 倍率=%.2f Widget=%s"),
			*LevelPanel->GetName(), *LevelPanel->GetActorLocation().ToCompactString(), DrawSize.X, DrawSize.Y,
			LevelPanel->PanelWidgetComponent ? static_cast<float>(LevelPanel->PanelWidgetComponent->GetComponentScale().X) : 1.0f,
			*PanelWidget->GetClass()->GetPathName());
	}
}

// ==================== 音 ====================

void AFishingTutorialGameMode::SetupAudio()
{
	ShutdownAudio(true);

	UWorld* World = GetWorld();

	// --- BGM（ループ資産に任せる。空間化なしの 2D・低音量） ---
	if (BgmSound)
	{
		BgmComponent = NewObject<UAudioComponent>(this, TEXT("TutorialBgm"));
		if (BgmComponent)
		{
			BgmComponent->bAllowSpatialization = false;
			BgmComponent->RegisterComponentWithWorld(World);
			BgmComponent->SetSound(BgmSound);
			BgmComponent->SetVolumeMultiplier(BgmVolumeMultiplier);
			BgmComponent->Play();
		}
	}

	// --- 短音（同時に 1 本だけ。通過音が割り込む） ---
	CueComponent = NewObject<UAudioComponent>(this, TEXT("TutorialCue"));
	if (CueComponent)
	{
		CueComponent->bAllowSpatialization = false;
		CueComponent->RegisterComponentWithWorld(World);
	}
}

void AFishingTutorialGameMode::PlayCue(USoundBase* InCue, bool bInterrupt, float InVolumeMultiplier)
{
	if (!InCue || !CueComponent)
	{
		return;
	}

	// 矯正音は最小間隔を空ける。同じ状態が続いても鳴らし直さない（呼び出し側は状態変化のときだけ呼ぶ）
	const double NowPlatformSec = FPlatformTime::Seconds();
	if (!bInterrupt && (NowPlatformSec - LastCueStartPlatformSec) < CorrectionCueMinIntervalSec)
	{
		return;
	}

	CueComponent->SetSound(InCue);
	CueComponent->SetVolumeMultiplier(InVolumeMultiplier);
	CueComponent->Stop();
	CueComponent->Play();
	LastCueStartPlatformSec = NowPlatformSec;

	// 提示（音・テキスト）と同じ更新の中で BGM を一瞬だけ下げる（Tick で戻す）
	if (BgmComponent)
	{
		BgmComponent->SetVolumeMultiplier(BgmDuckedMultiplier);
	}
	BgmDuckRemainingSeconds = BgmDuckSeconds;
}

void AFishingTutorialGameMode::ShutdownAudio(bool bDestroyComponents)
{
	if (BgmComponent)
	{
		BgmComponent->Stop();
		BgmComponent->SetVolumeMultiplier(BgmVolumeMultiplier);
		if (bDestroyComponents)
		{
			BgmComponent->DestroyComponent();
			BgmComponent = nullptr;
		}
	}
	if (CueComponent)
	{
		CueComponent->Stop();
		if (bDestroyComponents)
		{
			CueComponent->DestroyComponent();
			CueComponent = nullptr;
		}
	}
	BgmDuckRemainingSeconds = 0.0f;
}

// ==================== 正式コンポーネントの実値の読み取り ====================

float AFishingTutorialGameMode::ReadReadyRequiredDownPercent() const
{
	// RequiredDownPercent は正式コンポーネントの protected UPROPERTY。チーム規約により
	// getter を追加できないため、表示側と同じ反射読み取りを使う（LeeReelRpm と同一方式）
	static const FFloatProperty* ReadyDownPercentProperty =
		FindFProperty<FFloatProperty>(UFishingReadyStateComponent::StaticClass(), TEXT("RequiredDownPercent"));
	return (ReadyDownPercentProperty && ReadyRef)
		? ReadyDownPercentProperty->GetPropertyValue_InContainer(ReadyRef)
		: FallbackReadyDownPercent;
}

float AFishingTutorialGameMode::ResolveCatchingTargetPercent() const
{
	// RequiredUpDistance（頭上への距離 [cm]）は protected UPROPERTY のため反射で読む
	static const FFloatProperty* UpDistanceProperty =
		FindFProperty<FFloatProperty>(UFishingCatchingStateComponent::StaticClass(), TEXT("RequiredUpDistance"));
	const float UpDistanceCm = (UpDistanceProperty && CatchingRef)
		? UpDistanceProperty->GetPropertyValue_InContainer(CatchingRef)
		: FallbackCatchingUpDistance;

	// センサの正規化と同じ式で高さ割合へ換算: 0%=頭の下 BottomOffset、100%=頭の上 TopOffset
	const float BottomOffsetCm = DetectorRef ? DetectorRef->BottomOffset : 50.0f;
	const float TopOffsetCm = DetectorRef ? DetectorRef->TopOffset : 30.0f;
	const float RangeCm = FMath::Max(BottomOffsetCm + TopOffsetCm, 1.0f);
	return FMath::Clamp((BottomOffsetCm + UpDistanceCm) / RangeCm, 0.0f, 1.0f);
}

void AFishingTutorialGameMode::ResolveReelThresholds(float& OutMinRPM, float& OutMaxRPM) const
{
	OutMinRPM = 0.0f;
	OutMaxRPM = 0.0f;

	// 未入力の間は入力モードで使われる側の閾値（デスクトップ＝ホイール／実機＝スティック＝自転車）。
	// 表示と実判定で同じ値を使うため、最初の 1 回転から帯と判定が一致する
	float MinRPM = 0.0f;
	float WheelMaxRPM = 0.0f;
	float StickMaxRPM = 0.0f;
	float WheelMinRPM = 0.0f;
	if (ReelRef && LeeReelRpm::ReadReelRPMThresholds(ReelRef, MinRPM, WheelMaxRPM, StickMaxRPM, WheelMinRPM))
	{
		OutMinRPM = bDesktopInput ? WheelMinRPM : MinRPM;
		OutMaxRPM = bDesktopInput ? WheelMaxRPM : StickMaxRPM;
	}

	// 判定が実際に渡した値を最優先する（入力が始まった後は常にこちら）
	if (ReelRef && ReelRef->LastAppliedMinAllowedRPM > 0.0f && ReelRef->LastAppliedMaxAllowedRPM > 0.0f)
	{
		OutMinRPM = ReelRef->LastAppliedMinAllowedRPM;
		OutMaxRPM = ReelRef->LastAppliedMaxAllowedRPM;
	}
}

// ==================== デリゲート ハンドラ（記録のみ。ChangeState しない） ====================

void AFishingTutorialGameMode::HandleReadyCompleted(bool bIsSuccess)
{
	// 切替は Tick の UpdateSegmentPractice で行う（同期放送の中で ChangeState しない）
	if (bBound && Phase == ETutorialPhase::SegmentPractice
		&& Segment == ETutorialSegment::Ready && bIsSuccess && !bSegmentPassed)
	{
		bSegmentPassedRequest = true;
	}
}

void AFishingTutorialGameMode::HandleHandUpDownCompleted(bool bIsSuccess)
{
	if (!bBound || Phase != ETutorialPhase::SegmentPractice
		|| Segment != ETutorialSegment::HandUpDown || bSegmentPassed)
	{
		return;
	}

	// 練習モードでは持続的低品質の失敗は止めてあるため通常は飛ばない
	if (bIsSuccess)
	{
		bSegmentPassedRequest = true;
	}
	else
	{
		// 念のため飛んだ場合: 練習を黙ってやり直す（見本も「きみの ばん」も再生しない）
		bNeedRestartPractice = true;
	}
}

void AFishingTutorialGameMode::HandleReelCompleted(bool bIsSuccess)
{
	if (!bBound || Phase != ETutorialPhase::SegmentPractice
		|| Segment != ETutorialSegment::Reel || bSegmentPassed)
	{
		return;
	}

	if (bIsSuccess)
	{
		// 練習モードでは時間完了が止めてあるため通常は飛ばないが、飛んだら通過として扱う
		bSegmentPassedRequest = true;
	}
	else
	{
		// 正式の失敗（停止検知・連続ミス）: 練習を中断せず、その場で測定基線からやり直す
		bNeedRestartPractice = true;
		UE_LOG(LogFishing, Display, TEXT("[Tutorial] リールの正式な失敗を検知しましたが練習は続行します（基線をやり直します）"));
	}
}

void AFishingTutorialGameMode::HandleCatchingCompleted(bool bIsSuccess)
{
	if (bBound && Phase == ETutorialPhase::SegmentPractice
		&& Segment == ETutorialSegment::Catching && bIsSuccess && !bSegmentPassed)
	{
		bSegmentPassedRequest = true;
	}
}

void AFishingTutorialGameMode::HandleReelRPM(float NewRPM)
{
	// 練習中のリール段だけを対象にする（提示中・他段・完了後の残通知は無視する）。
	// ここでは分類と連続数を記録するだけ。カードは Tick の ObserveReelPractice が 1 箇所で決める
	if (!bBound || Phase != ETutorialPhase::SegmentPractice
		|| Segment != ETutorialSegment::Reel || !ReelRef
		|| bSegmentPassedRequest || bNeedRestartPractice || bSegmentPassed)
	{
		return;
	}

	// 直近の読みを覚えておく（ペダル機体の回転表示に使うだけ。判定には関与しない）
	LastObservedReelRPM = NewRPM;
	bHasObservedReelRPM = true;

	// 分類は実判定が使った閾値（LastApplied）と共通ユーティリティ（JudgeRPM と同一区間・優先順）で行う。
	// 未入力の通知は届かない前提だが、読めないときは練習モードの閾値で補う
	float MinRPM = ReelRef->LastAppliedMinAllowedRPM;
	float MaxRPM = ReelRef->LastAppliedMaxAllowedRPM;
	if (MinRPM <= 0.0f || MaxRPM <= 0.0f)
	{
		ResolveReelThresholds(MinRPM, MaxRPM);
	}
	if (MinRPM <= 0.0f || MaxRPM <= 0.0f)
	{
		return;
	}

	const EHandSpeedState RPMClass = LeeReelRpm::ClassifyRPM(MinRPM, MaxRPM, NewRPM);
	bReelInputBegun = true;
	LastReelActivityGameTime = GetWorld() ? GetWorld()->GetTimeSeconds() : LastReelActivityGameTime;

	if (RPMClass == EHandSpeedState::Good)
	{
		ConsecutiveGoodRPM++;
		ReelClass = ETutorialReelClass::Good;

		// 最初の速度適正は 1 回だけ音で知らせる（読み替えでは鳴らし直さない。直前の矯正音を切り上げて鳴らす）
		if (!bFirstGoodCuePlayed)
		{
			bFirstGoodCuePlayed = true;
			PlayCue(ArmCueSound, true, FirstGoodCueVolume);
		}

		if (ConsecutiveGoodRPM >= ReelGoodStreakRequired && !bSegmentPassed)
		{
			bSegmentPassedRequest = true;
		}
	}
	else
	{
		// 範囲外で連続 Good は途切れる。矯正音は分類が変わった瞬間だけ鳴らす（最小間隔は PlayCue 側）
		ConsecutiveGoodRPM = 0;
		const ETutorialReelClass NewClass = (RPMClass == EHandSpeedState::TooSlow) ? ETutorialReelClass::TooSlow : ETutorialReelClass::TooFast;
		if (NewClass != ReelClass)
		{
			PlayCue(RPMClass == EHandSpeedState::TooSlow ? TooSlowSound : TooFastSound, false, CorrectionCueVolume);
		}
		ReelClass = NewClass;
	}
}
