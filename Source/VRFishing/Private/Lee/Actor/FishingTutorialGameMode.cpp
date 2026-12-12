// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/Actor/FishingTutorialGameMode.h"

#include "Components/SceneComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "InputAction.h"
#include "Lee/Actor/FishingPreparationActor.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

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
	TutorialComponent = CreateDefaultSubobject<UFishingTutorialComponent>(TEXT("TutorialComponent"));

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

void AFishingTutorialGameMode::BeginPlay()
{
	Super::BeginPlay();

	TutorialComponent->OnTutorialCompleted.AddUniqueDynamic(this, &AFishingTutorialGameMode::HandleTutorialCompleted);
	TutorialComponent->StartTutorial();
}

bool AFishingTutorialGameMode::IsDesktopInput() const
{
	return TutorialComponent && TutorialComponent->IsDesktopInput();
}

bool AFishingTutorialGameMode::IsTutorialWorld(const UWorld* InWorld)
{
	return InWorld && (InWorld->GetAuthGameMode<AFishingTutorialGameMode>() != nullptr
		|| AFishingPreparationActor::IsPreparing(InWorld));
}

void AFishingTutorialGameMode::HandleTutorialCompleted()
{
	OnTutorialCompleted.Broadcast();
}
