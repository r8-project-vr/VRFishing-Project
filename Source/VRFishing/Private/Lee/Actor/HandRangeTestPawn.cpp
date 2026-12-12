// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/Actor/HandRangeTestPawn.h"
#include "Components/SceneComponent.h"
#include "Components/WidgetComponent.h"
#include "EnhancedInputComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Lee/Actor/FishingPreparationActor.h"
#include "Lee/component/ArmTrackerBridgeComponent.h"
#include "Lee/component/FishingRodVisualizerComponent.h"
#include "Lee/component/FishingStateHandUpDown.h"
#include "Lee/component/HandHeightDetectorComponent.h"
#include "Lee/component/HandRangeMeasurementComponent.h"
#include "Tanimura/Component/FishingStateManagerComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "VRFishingLog.h"

namespace
{
	/** @brief ガイドパネルの描画寸法 [px]。既定レイアウト（540x220 の下部固定）はこの中に収まる */
	const FVector2D GuidePanelDrawSize(600.0f, 300.0f);

	/** @brief パネルの法線（コンポーネントの +X）を基準ルートの原点へ向けるための相対 yaw [deg] */
	constexpr float GuidePanelFacingYawDeg = 180.0f;

	/** @brief 保持の導入期 [秒]。この間は探索と同じ動作文案のままにする（判定はこの間も続行する） */
	constexpr float HoldIntroSeconds = 0.25f;

	/** @brief 完了後ガイドの往復速度（全目盛り比率の 1 秒あたり）。BP_XRPawn 実測の 0.30 に合わせる */
	constexpr float GuideSpeedPerSec = 0.30f;

	/** @brief 端で待つ判定幅の比率。BP_XRPawn 実測の 0.20（範囲幅に掛けて使う） */
	constexpr float GuideWaitThresholdRatio = 0.20f;
}

AHandRangeTestPawn::AHandRangeTestPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	/** @brief 観察 Actor として使うため、プレイヤーには所有させない（所有するのは正式 Pawn） */
	AutoPossessPlayer = EAutoReceiveInput::Disabled;

	VROrigin = CreateDefaultSubobject<USceneComponent>(TEXT("VROrigin"));
	SetRootComponent(VROrigin);

	RangeMeasurement = CreateDefaultSubobject<UHandRangeMeasurementComponent>(TEXT("HandRangeMeasurement"));

	/** @brief 表示更新は測定の後ろで行う */
	AddTickPrerequisiteComponent(RangeMeasurement);

	// ガイドパネル: 世界空間・衝突なし・ウィンドウフォーカスなし。Widget は正式 Pawn を所有する
	// PlayerController が決まってから渡す
	GuideWidgetComponent = CreateDefaultSubobject<UWidgetComponent>(TEXT("GuideWidget"));
	GuideWidgetComponent->SetupAttachment(VROrigin);
	GuideWidgetComponent->SetWidgetSpace(EWidgetSpace::World);
	GuideWidgetComponent->SetDrawSize(GuidePanelDrawSize);
	GuideWidgetComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GuideWidgetComponent->SetWindowFocusable(false);
	ApplyPanelTransform();

	/** @brief 再測定だけを受け取る（A ボタン）。手の移動もマッピングも正式 Pawn に任せる */
	static ConstructorHelpers::FObjectFinder<UInputAction> RestartActionFinder(
		TEXT("/Game/Input/Actions/IA_DebugTitleConfirm.IA_DebugTitleConfirm"));
	if (RestartActionFinder.Succeeded())
	{
		RestartAction = RestartActionFinder.Object;
	}
}

void AHandRangeTestPawn::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyPanelTransform();

#if WITH_EDITOR
	if (GuideWidgetComponent && GetWorld() && !GetWorld()->IsGameWorld())
	{
		/** @brief レベルのビューポートで選択済みの Widget Blueprint をプレビューする */
		GuideWidgetComponent->SetWidgetClass(GuideWidgetClass);
	}
#endif
}

void AHandRangeTestPawn::BeginPlay()
{
	Super::BeginPlay();

	if (!IsEnabledForMeasurement())
	{
		SetActorTickEnabled(false);
		RangeMeasurement->SetComponentTickEnabled(false);
		GuideWidgetComponent->SetVisibility(false);
		return;
	}

	if (const UFishingPromptData* PromptData = UFishingPromptData::GetDefaultPrompts())
	{
		MeasurementTexts = PromptData->Measurement;
	}

	ApplyPanelTransform();
	RangeMeasurement->OnHandRangeCompleted.AddDynamic(this, &AHandRangeTestPawn::HandleMeasurementCompleted);
}

void AHandRangeTestPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	/** @brief 自分で積んだ再測定入力だけを外す（正式 Pawn の入力スタックには触らない） */
	ReleaseRestartInput();
	RangeMeasurement->OnHandRangeCompleted.RemoveDynamic(this, &AHandRangeTestPawn::HandleMeasurementCompleted);

	// パネルから Widget を外して参照を切る（所有 Player が無くなった後に残さない）
	if (GuideWidgetComponent)
	{
		GuideWidgetComponent->SetWidget(nullptr);
	}
	GuideWidget = nullptr;

	Super::EndPlay(EndPlayReason);
}

void AHandRangeTestPawn::TryBindFormalPawn()
{
	/** @brief ローカルの PlayerController が所有する正式 Pawn（GameMode の DefaultPawnClass = BP_XRPawn）を待つ */
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	APawn* FormalPawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	if (!FormalPawn || FormalPawn == this)
	{
		return;
	}

	/** @brief 正式 Pawn 側の初期化がまだなら次のフレームで再試行する（準備待ちの間はログを出さない） */
	UHandHeightDetectorComponent* Detector = FormalPawn->FindComponentByClass<UHandHeightDetectorComponent>();
	UArmTrackerBridgeComponent* Bridge = FormalPawn->FindComponentByClass<UArmTrackerBridgeComponent>();
	if (!Detector || !Bridge || !RangeMeasurement)
	{
		return;
	}

	if (!RangeMeasurement->BindExternalDependencies(Detector, Bridge))
	{
		return;
	}

	/** @brief 統合レベルの釣り状態と表示の切替は準備フローに任せる */
	if (!AFishingPreparationActor::IsPreparing(GetWorld()))
	{
		StopFishingGameplay(FormalPawn);
	}
	SetupGuideWidget(PlayerController);
	SetupRestartInput(PlayerController);

	bObservationBound = true;
	UE_LOG(LogFishing, Display, TEXT("[HandRangeTest] 正式 Pawn の観察を開始します: %s"), *FormalPawn->GetName());
}

bool AHandRangeTestPawn::IsMeasurementComplete() const
{
	return RangeMeasurement && RangeMeasurement->GetResult().bValid;
}

void AHandRangeTestPawn::FinishMeasurement()
{
	if (bMeasurementFinished || !IsMeasurementComplete())
	{
		return;
	}

	bMeasurementFinished = true;
	RangeMeasurement->SetComponentTickEnabled(false);
	SetActorTickEnabled(false);
	ReleaseRestartInput();
	if (GuideWidgetComponent)
	{
		GuideWidgetComponent->SetVisibility(false);
		GuideWidgetComponent->SetWidget(nullptr);
	}
	GuideWidget = nullptr;

	const FHandRangeResult Result = RangeMeasurement->GetResult();
	UHandHeightDetectorComponent* Detector = RangeMeasurement->HandDetectorRef.Get();
	if (!IsValid(Detector) || !Detector->SetSessionHeightCalibration(Result.LowPercentPoints / 100.0f,
			Result.HighPercentPoints / 100.0f, bMeasurementUsedExternalData))
	{
		UE_LOG(LogFishing, Warning, TEXT("[HandRangeTest] 測定範囲を適用できないため既存の目盛りで続行します"));
	}
}

void AHandRangeTestPawn::StopFishingGameplay(APawn* InFormalPawn)
{
	if (UFishingStateManagerComponent* StateManager = InFormalPawn->FindComponentByClass<UFishingStateManagerComponent>())
	{
		StateManager->ChangeState(nullptr);
		StateManager->SetComponentTickEnabled(false);
	}

	/** @brief 釣り竿はパネルを塞ぐので、このレベルだけ見えなくする */
	HideOwnedRodActors(InFormalPawn);
}

void AHandRangeTestPawn::HideOwnedRodActors(APawn* InFormalPawn)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	/** @brief 竿のクラスは正式 Pawn の竿コンポーネントが持つ（竿は生成済みなので読み込み済み）。コンポーネントが無ければ何も隠さない */
	const UFishingRodVisualizerComponent* RodVisualizer = InFormalPawn->FindComponentByClass<UFishingRodVisualizerComponent>();
	if (!RodVisualizer)
	{
		return;
	}
	UClass* const RodClass = RodVisualizer->RodActorClass.Get();
	UClass* const RodAnchorClass = RodVisualizer->RodActorClassAnchor;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		/** @brief 所有者が正式 Pawn で、クラスが竿クラス（またはその固定参照）に一致するときだけ隠す */
		const bool bIsRod = (RodClass && It->IsA(RodClass)) || (RodAnchorClass && It->IsA(RodAnchorClass));
		if (bIsRod && It->GetOwner() == InFormalPawn)
		{
			It->SetActorHiddenInGame(true);
		}
	}
}

void AHandRangeTestPawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bObservationBound)
	{
		TryBindFormalPawn();
	}
	if (!bObservationBound || !RangeMeasurement || !GuideWidget)
	{
		return;
	}

	const FHandRangeSnapshot Snapshot = RangeMeasurement->GetSnapshot();

	// 完了の立ち上がりだけを拾う。結果文案と往復ガイドの目標はこの瞬間に初期化する
	if (Snapshot.Phase == EHandRangePhase::Completed && LastPhase != EHandRangePhase::Completed)
	{
		const FHandRangeResult& Result = Snapshot.Result;
		// 2 行構成（端点の往復 / 範囲）。運動の矢印と重測定の案内（最終行）の空間を確保する
		ResultPromptText = MeasurementTexts.FormatResult(
			Result.LowPercentPoints, Result.HighPercentPoints, Result.RangePercentPoints);
		// ガイドは測った上端から待ち状態で始める（完了時は手が上端付近にいるため）。
		// 上下限が一致する結果（方向閾値 0 で同一端点を測った場合）は往復の空間が無いため
		// ガイドを無効化し、結果の表示だけにする（破線の往復が点で点滅しないように）
		bGuideActive = Result.bValid && Result.HighPercentPoints > Result.LowPercentPoints;
		GuideTargetPercent = Result.HighPercentPoints / 100.0f;
		GuideArrowState = EFishArrowState::WaitingAtTop;
		UE_LOG(LogFishing, Display, TEXT("[HandRangeTest] 測定完了: 低=%.1f%% 高=%.1f%% 範囲=%.1fpp"),
			Result.LowPercentPoints, Result.HighPercentPoints, Result.RangePercentPoints);
	}
	// 重測定の開始で旧ガイドを落とす（次の完了で新しい上下限で作り直す）
	if (Snapshot.Phase != EHandRangePhase::Completed)
	{
		bGuideActive = false;
	}
	LastPhase = Snapshot.Phase;

	// 有効サンプルの間だけガイドを進める。断流中は位置と状態を凍結し（結果も出し続ける）、
	// 実線（表示値）は測定範囲へ挟まずセンサ値をそのまま渡す
	if (bGuideActive && Snapshot.bSampleValid)
	{
		const float LowPercent = Snapshot.Result.LowPercentPoints / 100.0f;
		const float HighPercent = Snapshot.Result.HighPercentPoints / 100.0f;
		UFishingStateHandUpDown::UpdateArrowGuide(GuideTargetPercent, GuideArrowState, LowPercent, HighPercent,
			GuideSpeedPerSec, GuideWaitThresholdRatio, Snapshot.CurrentPercent, DeltaTime);
	}

	GuideWidget->ApplyGuideInput(BuildGuideInput(Snapshot));
}

void AHandRangeTestPawn::SetupGuideWidget(APlayerController* InPlayerController)
{
	if (!InPlayerController || !GuideWidgetComponent)
	{
		UE_LOG(LogFishing, Warning, TEXT("[HandRangeTest] PlayerController かパネルが取得できないためガイドを表示できません"));
		return;
	}

	// 同じ所有 Player の Widget はそのまま使う（GetOwningPlayer は所有する PlayerController を返す）
	if (GuideWidget && GuideWidget->GetOwningPlayer() == InPlayerController)
	{
		return;
	}

	// ネイティブ UI の初期化には有効な PlayerContext が要るため、パネルに World から生成させず
	// 正式 Pawn を所有するローカル PlayerController から生成してから渡す
	const TSubclassOf<UArmGuideWidget> WidgetClass = GuideWidgetClass
		? GuideWidgetClass.Get()
		: UArmGuideWidget::StaticClass();
	UArmGuideWidget* NewGuide = CreateWidget<UArmGuideWidget>(InPlayerController, WidgetClass);
	if (!NewGuide && GuideWidgetClass)
	{
		UE_LOG(LogFishing, Warning, TEXT("[HandRangeTest] 指定のガイドを生成できないため既定のガイドを使います"));
		NewGuide = CreateWidget<UArmGuideWidget>(InPlayerController);
	}
	if (!NewGuide)
	{
		UE_LOG(LogFishing, Warning, TEXT("[HandRangeTest] ガイド Widget の生成に失敗しました"));
		return;
	}

	// WBP テンプレート無し指定で呼ぶ。メソッド末尾の共通処理だけが走り、提示文へ領域幅の
	// 折り返し（HAlign_Fill）と中央寄せが設定される（長い提示文がパネル幅で 2〜3 行に折れる。
	// パネル・文字エリアの既定レイアウトと資産は変更しない）
	NewGuide->ApplyDesignerTemplate(nullptr, nullptr);

	GuideWidget = NewGuide;
	GuideWidgetComponent->SetWidget(NewGuide);
}

void AHandRangeTestPawn::ApplyPanelTransform() const
{
	if (!GuideWidgetComponent || bUseGuideComponentTransform)
	{
		return;
	}

	// 基準ルートのローカル空間で正面へ置く（+X がプレイヤーの正面）。パネルの法線（+X）をルート原点へ向ける
	GuideWidgetComponent->SetRelativeLocation(FVector(PanelDistanceAhead, PanelOffsetRight, PanelOffsetUp));
	GuideWidgetComponent->SetRelativeRotation(FRotator(0.0f, GuidePanelFacingYawDeg, 0.0f));
	GuideWidgetComponent->SetRelativeScale3D(FVector(PanelWorldScale));
}

void AHandRangeTestPawn::SetupRestartInput(APlayerController* InPlayerController)
{
	if (!InPlayerController)
	{
		return;
	}

	if (RestartInputComponent && RestartInputBoundWith.Get() == InPlayerController)
	{
		return;
	}
	ReleaseRestartInput();

	/** @brief 正式 Pawn の入力コンポーネントとは別に、再測定だけを束ねた入力コンポーネントを作って積む */
	RestartInputComponent = NewObject<UEnhancedInputComponent>(this, TEXT("HandRangeRestartInput"));
	if (!RestartInputComponent)
	{
		return;
	}
	const bool bIntegrated = AFishingPreparationActor::IsPreparing(GetWorld());
	if (bIntegrated)
	{
		RestartInputComponent->Priority = 1;
	}
	RestartInputComponent->RegisterComponent();

	/** @brief A ボタン（IA_DebugTitleConfirm）。入力は消費しないので正式 Pawn の処理を妨げない */
	if (RestartAction)
	{
		RestartInputComponent->BindAction(
			RestartAction, ETriggerEvent::Started, this, &AHandRangeTestPawn::HandleRestartAction)
			.SetShouldConsume(false);
	}

	/** @brief 測定中のみ、同じ R キーでレベル側のタイトル復帰まで実行されるのを防ぐ。 */
	if (bIntegrated)
	{
		if (const UInputAction* ReturnTitle = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_ReturnTitle.IA_ReturnTitle")))
		{
			for (const ETriggerEvent Event : { ETriggerEvent::Started, ETriggerEvent::Triggered, ETriggerEvent::Completed })
			{
				RestartInputComponent->BindActionValueLambda(ReturnTitle, Event, [](const FInputActionValue&) {})
					.SetShouldConsume(true);
			}
		}
	}

	/** @brief 共用の入力マッピングは変更せず、再測定の押下だけを受け取る。 */
	FInputKeyBinding& KeyBinding = RestartInputComponent->UInputComponent::BindKey(
		EKeys::R, IE_Pressed, this, &AHandRangeTestPawn::HandleRestartKey);
	KeyBinding.bConsumeInput = false;

	InPlayerController->PushInputComponent(RestartInputComponent);
	RestartInputBoundWith = InPlayerController;
}

void AHandRangeTestPawn::ReleaseRestartInput()
{
	if (RestartInputComponent)
	{
		if (APlayerController* PlayerController = RestartInputBoundWith.Get())
		{
			PlayerController->PopInputComponent(RestartInputComponent);
		}
		RestartInputComponent->DestroyComponent();
		RestartInputComponent = nullptr;
	}
	RestartInputBoundWith.Reset();
}

void AHandRangeTestPawn::HandleRestartAction(const FInputActionInstance& Instance)
{
	RestartMeasurement();
}

void AHandRangeTestPawn::HandleRestartKey()
{
	RestartMeasurement();
}

void AHandRangeTestPawn::RestartMeasurement()
{
	if (bMeasurementFinished || !RangeMeasurement)
	{
		return;
	}

	// A と R が同じ押下で重なっても、リセット対象が無い 2 回目は何もしない
	const FHandRangeSnapshot Snapshot = RangeMeasurement->GetSnapshot();
	if (Snapshot.Phase == EHandRangePhase::Idle && !Snapshot.Result.bValid)
	{
		return;
	}

	RangeMeasurement->ResetMeasurement();
	LastPhase = EHandRangePhase::Idle;
	bGuideActive = false;
	UE_LOG(LogFishing, Display, TEXT("[HandRangeTest] 再測定を開始しました"));
}

void AHandRangeTestPawn::HandleMeasurementCompleted(const FHandRangeResult& Result)
{
	const UHandHeightDetectorComponent* Detector = RangeMeasurement->HandDetectorRef.Get();
	bMeasurementUsedExternalData = Detector && Detector->IsUsingExternalData();
}

FArmGuideInput AHandRangeTestPawn::BuildGuideInput(const FHandRangeSnapshot& InSnapshot)
{
	FArmGuideInput Input;
	Input.Mode = EArmGuideMode::Measurement;
	Input.bHandValid = InSnapshot.bSampleValid;
	Input.HandPercent = InSnapshot.CurrentPercent;

	// 保持の経過秒（窓の先頭標本からのソース時刻差）。測定側は導入期も標本化と計時を続けているため、
	// ここでの切り替えは表示だけの話
	const float HeldSeconds = RangeMeasurement
		? static_cast<float>(RangeMeasurement->HoldSeconds) - InSnapshot.HoldRemainingSeconds
		: 0.0f;

	switch (InSnapshot.Phase)
	{
	case EHandRangePhase::Idle:
		// 信号待ち: 腕も矢印も出さず、待機文案だけを出す
		Input.MeasurementPromptText = MeasurementTexts.WaitingSignalText;
		break;

	case EHandRangePhase::TrackingLow:
		if (InSnapshot.bAtScaleBottom)
		{
			// これ以上下がれない位置にいる: 方向矢印ではなく「上げてから下ろす」へ誘導する
			Input.MeasurementPromptText = MeasurementTexts.LiftBeforeLowerText;
		}
		else
		{
			Input.bShowArrow = true;
			Input.ArrowState = EFishArrowState::MovingDown;
			Input.MeasurementPromptText = MeasurementTexts.MoveDownText;
			Input.MeasurementStatusText = MeasurementTexts.ComfortableLowText;
		}
		break;

	case EHandRangePhase::TrackingHigh:
		Input.bShowArrow = true;
		Input.ArrowState = EFishArrowState::MovingUp;
		Input.MeasurementPromptText = MeasurementTexts.MoveUpText;
		Input.MeasurementStatusText = MeasurementTexts.ComfortableHighText;
		break;

	case EHandRangePhase::HoldingLow:
	case EHandRangePhase::HoldingHigh:
		if (HeldSeconds < HoldIntroSeconds)
		{
			// 導入期（窓の先頭から 0.25 秒）: 動き始めの 3pp 直後から「止まって」提示が出るのを避け、
			// 対応する探索フェーズと同じ動作文案のままにする（破線・残り時間も出さない）
			const bool bIsLow = (InSnapshot.Phase == EHandRangePhase::HoldingLow);
			Input.bShowArrow = true;
			Input.ArrowState = bIsLow ? EFishArrowState::MovingDown : EFishArrowState::MovingUp;
			Input.MeasurementPromptText = bIsLow ? MeasurementTexts.MoveDownText : MeasurementTexts.MoveUpText;
			Input.MeasurementStatusText = bIsLow ? MeasurementTexts.ComfortableLowText : MeasurementTexts.ComfortableHighText;
		}
		else
		{
			// 安定期: 破線を保持窓の先頭標本へ向け、残り時間を数える（完了は 2 秒維持のまま）
			Input.bTargetValid = true;
			Input.TargetPercent = InSnapshot.HoldTargetPercent;
			Input.bShowTimer = true;
			Input.RemainingSeconds = InSnapshot.HoldRemainingSeconds;
			Input.MeasurementPromptText = MeasurementTexts.HoldStillText;
		}
		break;

	case EHandRangePhase::Completed:
		// 結果は信号が途切れても出し続ける（腕は手位置が有効な間だけ表示）。
		// 破線は測った範囲を往復し、実線はセンサ値のまま（範囲へ挟まない）
		Input.MeasurementPromptText = ResultPromptText;
		Input.MeasurementStatusText = MeasurementTexts.RetestText;
		if (bGuideActive)
		{
			Input.bTargetValid = true;
			Input.TargetPercent = GuideTargetPercent;
			// 待ち・移動のどちらでもガイドの実状態を矢印へ渡す（矢印の表示は移動中だけ）
			Input.ArrowState = GuideArrowState;

			if (GuideArrowState == EFishArrowState::WaitingAtTop)
			{
				// 上端で手を待っている（既存 UI の口径: 待ち中は矢印を出さず短い案内を出す）
				Input.MeasurementStatusText = MeasurementTexts.WaitAtTopText;
			}
			else if (GuideArrowState == EFishArrowState::WaitingAtBottom)
			{
				Input.MeasurementStatusText = MeasurementTexts.WaitAtBottomText;
			}
			else
			{
				// 移動中は向きの矢印を出す（最終行は重測定の案内のまま）
				Input.bShowArrow = true;
			}
		}
		break;

	default:
		break;
	}
	return Input;
}

AHandRangeTestGameMode::AHandRangeTestGameMode()
{
	/** @brief 正式 Pawn（BP_XRPawn）を硬参照で既定 Pawn へ指定する（ソフト参照では cook 収録されないため） */
	static ConstructorHelpers::FClassFinder<APawn> FormalPawnFinder(
		TEXT("/Game/XRFramework/Blueprints/BP_XRPawn"));
	if (FormalPawnFinder.Succeeded())
	{
		DefaultPawnClass = FormalPawnFinder.Class;
	}
}
