// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/widget/ArmGuideWidget.h"
// 2026.10.21 Lee startーーー 原図腕ガイド（自己構築 UMG） ーーー
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Margin.h"
#include "Lee/Actor/FishingPromptData.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Materials/MaterialInterface.h"
#include "VRFishingLog.h"
// 2026.10.21 Lee endーーー

namespace
{
	/** @brief 測定モード（Measurement）の提示文フォントサイズ [px]。結果 3 行＋案内 1 行を
	 *  狭い提示エリアへ収めるための縮小値（他モードの既定値は触らない） */
	constexpr float MeasurementPromptFontSize = 28.0f;

	/** @brief 測定モードの最終行フォントサイズ [px] */
	constexpr float MeasurementTimerFontSize = 24.0f;
}

UArmGuideWidget::UArmGuideWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
#if WITH_EDITORONLY_DATA
	DesignerPreviewInput.Mode = EArmGuideMode::HandUpDown;
	DesignerPreviewInput.bHandValid = true;
	DesignerPreviewInput.HandPercent = 0.35f;
	DesignerPreviewInput.bTargetValid = true;
	DesignerPreviewInput.TargetPercent = 0.8f;
	DesignerPreviewInput.ArrowState = EFishArrowState::MovingUp;
	DesignerPreviewInput.bShowTimer = true;
	DesignerPreviewInput.RemainingSeconds = 12.0f;
#endif

	// 原図テクスチャ／破線マテリアルをハード参照で既定指定する（パッケージ収集を保証するため）。
	// アセット未導入時はここで警告ログのみで null になり、実行時は該当 Image を静かに非表示へ縮退する
	static ConstructorHelpers::FObjectFinder<UTexture2D> TextureFinder(TEXT("/Game/UI/ArmGuide/T_ArmOriginal.T_ArmOriginal"));
	if (TextureFinder.Succeeded())
	{
		ArmTexture = TextureFinder.Object;
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialFinder(TEXT("/Game/UI/ArmGuide/M_ArmGuideDashed.M_ArmGuideDashed"));
	if (MaterialFinder.Succeeded())
	{
		DashedArmMaterial = MaterialFinder.Object;
	}
}

// 2026.10.21 Lee startーーー WidgetTree 自己構築（BP 資産不要の純 C++ 子 Widget） ーーー
void UArmGuideWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 二次構築対策：RootWidget が既にある（再初期化された）場合は壊さず流用する
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildWidgetTree();
	}
}

void UArmGuideWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

#if WITH_EDITORONLY_DATA
	ApplyDesignerPreview();
#endif
}

void UArmGuideWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();

#if WITH_EDITORONLY_DATA
	ApplyDesignerPreview();
#endif
}

#if WITH_EDITORONLY_DATA
void UArmGuideWidget::ApplyDesignerPreview()
{
	if (!IsDesignTime() || !HasDesignerLayout())
	{
		return;
	}

	FArmGuideInput PreviewInput = DesignerPreviewInput;
	if (PreviewInput.Mode == EArmGuideMode::Measurement)
	{
		if (const UFishingPromptData* PromptData = UFishingPromptData::GetDefaultPrompts())
		{
			const FHandRangePromptTexts& Texts = PromptData->Measurement;
			PreviewInput.MeasurementStatusText = FText::GetEmpty();
			/** @brief 残り時間は保持、残り時間のない破線は測定完了の表示例にする。 */
			if (PreviewInput.bTargetValid && !PreviewInput.bShowTimer)
			{
				constexpr float SampleLow = 18.0f;
				constexpr float SampleHigh = 76.0f;
				PreviewInput.MeasurementPromptText = Texts.FormatResult(SampleLow, SampleHigh, SampleHigh - SampleLow);
				switch (PreviewInput.ArrowState)
				{
				case EFishArrowState::WaitingAtTop:
					PreviewInput.MeasurementStatusText = Texts.WaitAtTopText;
					break;
				case EFishArrowState::WaitingAtBottom:
					PreviewInput.MeasurementStatusText = Texts.WaitAtBottomText;
					break;
				default:
					PreviewInput.MeasurementStatusText = Texts.RetestText;
					break;
				}
			}
			else if (!PreviewInput.bHandValid)
			{
				PreviewInput.bShowTimer = false;
				PreviewInput.MeasurementPromptText = Texts.WaitingSignalText;
			}
			else if (PreviewInput.bShowTimer)
			{
				PreviewInput.MeasurementPromptText = Texts.HoldStillText;
			}
			else if (!PreviewInput.bShowArrow)
			{
				PreviewInput.MeasurementPromptText = Texts.LiftBeforeLowerText;
			}
			else
			{
				const bool bMovingDown = PreviewInput.ArrowState == EFishArrowState::MovingDown;
				PreviewInput.MeasurementPromptText = bMovingDown ? Texts.MoveDownText : Texts.MoveUpText;
				PreviewInput.MeasurementStatusText = bMovingDown ? Texts.ComfortableLowText : Texts.ComfortableHighText;
			}
		}
	}

	ApplyArmBrushes();
	SynchronizeDesignerArmLayout();
	UpdateGuideDisplay(PreviewInput);
}
#endif

void UArmGuideWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 腕 2 枚のブラシ（実線＝原図テクスチャ／破線＝マテリアル）
	ApplyArmBrushes();
	SynchronizeDesignerArmLayout();

	// 初回同期：途中生成でも現在入力（既定は Hidden）を即時反映する
	ApplyGuideInput(LastInput);
}

TSharedRef<SWidget> UArmGuideWidget::RebuildWidget()
{
	// エディタの預覧（WBP デザイナー／レベルビューポート）では有効な PlayerContext が無いため
	// NativeOnInitialized／NativeConstruct が呼ばれず、木が空のまま描画されない。
	// 根が無ければ Super が根を読む前にここで組み立て、ブラシを用意して最後の入力を反映する（冪等）。
	// ゲーム中は Initialize→NativeOnInitialized で構築済みのため何もしない（本編 HUD の経路は不変）
	if (!WidgetTree)
	{
		Initialize();
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildWidgetTree();
		ApplyArmBrushes();
		ApplyGuideInput(LastInput);
	}
	return Super::RebuildWidget();
}

bool UArmGuideWidget::HasDesignerLayout() const
{
	return !bUsesNativeWidgetTree && WidgetTree && RootCanvas && WidgetTree->RootWidget.Get() == RootCanvas.Get()
		&& PanelBorder && GuideCanvas && PromptBox && ArrowText && PromptText && TimerText
		&& SolidArmImage && SolidArmImage->GetParent() == GuideCanvas.Get() && Cast<UCanvasPanelSlot>(SolidArmImage->Slot)
		&& DashedArmImage && DashedArmImage->GetParent() == GuideCanvas.Get() && Cast<UCanvasPanelSlot>(DashedArmImage->Slot);
}

void UArmGuideWidget::SynchronizeDesignerArmLayout()
{
	if (bEmbedded || !HasDesignerLayout())
	{
		return;
	}

	const UCanvasPanelSlot* SolidSlot = CastChecked<UCanvasPanelSlot>(SolidArmImage->Slot);
	UCanvasPanelSlot* DashedSlot = CastChecked<UCanvasPanelSlot>(DashedArmImage->Slot);
	DashedSlot->SetLayout(SolidSlot->GetLayout());
	DashedSlot->SetAutoSize(SolidSlot->GetAutoSize());
	if (SolidSlot->GetAutoSize())
	{
		const auto BrushSize = SolidArmImage->GetBrush().GetImageSize();
		DashedArmImage->SetDesiredSizeOverride(FVector2D(BrushSize.X, BrushSize.Y));
	}
	DashedArmImage->SetRenderTransformPivot(SolidArmImage->GetRenderTransformPivot());
}

void UArmGuideWidget::ApplyArmBrushes()
{
	bSolidArmBrushReady = false;
	bDashedArmBrushReady = false;

	// ---- 実線アーム：原図テクスチャをそのまま貼る（画素は無加工） ----
	if (SolidArmImage)
	{
		bSolidArmBrushReady = !bUsesNativeWidgetTree && SolidArmImage->GetBrush().GetResourceObject();
		if (!bSolidArmBrushReady && ArmTexture)
		{
			SolidArmImage->SetBrushFromTexture(ArmTexture);
			bSolidArmBrushReady = true;
		}
		if (!bSolidArmBrushReady)
		{
			UE_LOG(LogFishing, Warning, TEXT("[ArmGuide] T_ArmOriginal が未導入のため実線アームを非表示にします（scripts/import_arm_assets.py を実行してください）"));
		}
	}

	// ---- 破線アーム：同源 alpha の UI マテリアルを貼る ----
	if (DashedArmImage)
	{
		bDashedArmBrushReady = !bUsesNativeWidgetTree && DashedArmImage->GetBrush().GetResourceObject();
		if (!bDashedArmBrushReady && DashedArmMaterial)
		{
			DashedArmImage->SetBrushFromMaterial(DashedArmMaterial);
			bDashedArmBrushReady = true;
		}
		if (!bDashedArmBrushReady)
		{
			UE_LOG(LogFishing, Warning, TEXT("[ArmGuide] M_ArmGuideDashed が未生成のため破線アームを非表示にします（scripts/import_arm_assets.py を実行してください）"));
		}
	}
}
// 2026.10.21 Lee endーーー

// 2026.10.21 Lee startーーー 入力適用（変化検出付き・点滅なし・補間なし） ーーー
void UArmGuideWidget::ApplyGuideInput(const FArmGuideInput& InInput)
{
	// モード切替時だけ文字サイズを切り替える（LastInput 更新の前に判定する）。
	// Measurement は結果 3 行＋案内 1 行を狭い提示エリアへ収めるため縮小フォントを使い、
	// 他モードへ戻るときは既定サイズへ復帰させる。同モード中の毎フレーム呼び出しでは何もしない
	const bool bMeasurement = (InInput.Mode == EArmGuideMode::Measurement);
	if (bUsesNativeWidgetTree && bMeasurement != (LastInput.Mode == EArmGuideMode::Measurement))
	{
		SetupTextStyle(PromptText, bMeasurement ? MeasurementPromptFontSize : PromptFontSize);
		SetupTextStyle(TimerText, bMeasurement ? MeasurementTimerFontSize : TimerFontSize);
	}

	LastInput = InInput;
	UpdateGuideDisplay(LastInput);
}

void UArmGuideWidget::UpdateGuideDisplay(const FArmGuideInput& InInput)
{
	if (!RootCanvas)
	{
		return;
	}

	const bool bShowPanel = (InInput.Mode != EArmGuideMode::Hidden);
	SetPanelVisible(bShowPanel);
	if (!bShowPanel)
	{
		return;
	}

	// ---- モード別の表示内容決定（純表示ロジック。ゲーム判定には触れない） ----
	bool bShowSolid = false;
	bool bShowDashed = false;
	bool bShowArrow = false;
	bool bShowTimer = false;
	FText ArrowGlyph;
	FText PromptString;
	FText TimerString;

	// 残り時間は秒の切り上げで 1 秒単位表示（回数は表示しない）。上下運動と測定モードで共用する
	const FText CountdownString = FText::FromString(FString::Printf(TEXT("のこり %d びょう"), FMath::CeilToInt32(FMath::Max(0.0f, InInput.RemainingSeconds))));

	// Ready の達成判定は表示用の比較（本番判定は ReadyState 側）。無効データは 0 と見なさない
	const bool bReadyMeets = (InInput.bHandValid && InInput.bTargetValid && InInput.HandPercent <= InInput.TargetPercent);

	switch (InInput.Mode)
	{
	case EArmGuideMode::Ready:
		bShowSolid = InInput.bHandValid;
		bShowDashed = (InInput.bHandValid && InInput.bTargetValid);
		if (InInput.bHandValid && InInput.bTargetValid)
		{
			// 両方有効：表示用の達成比較（本番判定は ReadyState 側）。保持タイマーはミラー表示しない
			PromptString = bReadyMeets ? ReadyHoldText : ReadyLowerText;
		}
		else
		{
			// センサ無効／閾値の反射読み取り失敗：判定不能のため中性の待機文案のみ出す
			// （「おろして」指示も達成提示も出さない。0 を達成扱いにしないため）
			PromptString = WaitingForHandText;
		}
		break;

	case EArmGuideMode::HandUpDown:
		bShowSolid = InInput.bHandValid;
		bShowDashed = (InInput.bHandValid && InInput.bTargetValid);
		if (InInput.bHandValid)
		{
			switch (InInput.ArrowState)
			{
			case EFishArrowState::MovingUp:
				PromptString = UpDownRiseText;
				ArrowGlyph = ArrowUpGlyph;
				bShowArrow = true;
				break;
			case EFishArrowState::MovingDown:
				PromptString = UpDownLowerText;
				ArrowGlyph = ArrowDownGlyph;
				bShowArrow = true;
				break;
			case EFishArrowState::WaitingAtTop:
				PromptString = UpDownMoreTopText;
				break;
			case EFishArrowState::WaitingAtBottom:
			default:
				PromptString = UpDownMoreBottomText;
				break;
			}
		}
		else
		{
			// センサ無効：目標・矢印を隠し中性の待機文案のみ（既定 0% を有効な動作として扱わない）
			PromptString = WaitingForHandText;
		}
		bShowTimer = InInput.bShowTimer;
		TimerString = CountdownString;
		break;

	case EArmGuideMode::Catching:
		// つりあげ：実線＋上矢印のみ。目標破線なし・計時なし（終了は実状態切替のみ）
		bShowSolid = InInput.bHandValid;
		bShowDashed = false;
		if (InInput.bHandValid)
		{
			PromptString = CatchingLiftText;
			ArrowGlyph = ArrowUpGlyph;
			bShowArrow = true;
		}
		else
		{
			// センサ無効：矢印も隠して中性の待機文案（0% を挙上動作ありと扱わない）
			PromptString = WaitingForHandText;
		}
		break;

	case EArmGuideMode::Measurement:
		// 測定モード: 出す内容は追加入力で決める（本 Widget は測定状態を知らない）。
		// 手位置が無効な間（信号待ち）は腕も破線も矢印も出さない
		bShowSolid = InInput.bHandValid;
		bShowDashed = (InInput.bHandValid && InInput.bTargetValid);
		bShowArrow = (InInput.bHandValid && InInput.bShowArrow);
		switch (InInput.ArrowState)
		{
		case EFishArrowState::MovingUp:
			ArrowGlyph = ArrowUpGlyph;
			break;
		case EFishArrowState::MovingDown:
			ArrowGlyph = ArrowDownGlyph;
			break;
		default:
			// 上昇／下降以外の矢印状態では出さない
			bShowArrow = false;
			break;
		}
		PromptString = InInput.MeasurementPromptText;
		// 最終行: 残り時間の指定があれば残り時間、無ければ状態テキスト（空なら出さない）
		TimerString = InInput.bShowTimer ? CountdownString : InInput.MeasurementStatusText;
		bShowTimer = !TimerString.IsEmpty();
		break;

	case EArmGuideMode::Hidden:
	default:
		break;
	}

	// アセット未導入の縮退（brush 適用済みフラグで判定）
	if (bShowSolid && !bSolidArmBrushReady)
	{
		bShowSolid = false;
	}
	if (bShowDashed && !bDashedArmBrushReady)
	{
		bShowDashed = false;
	}

	// ---- 腕 2 枚：角度は毎フレームの実データへ直接追従（補間・自前アニメなし） ----
	if (SolidArmImage)
	{
		SolidArmImage->SetVisibility(bShowSolid ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		SolidArmImage->SetRenderTransformAngle(ComputeArmAngleDeg(InInput.bHandValid ? InInput.HandPercent : 1.0f));
	}
	if (DashedArmImage)
	{
		DashedArmImage->SetVisibility(bShowDashed ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		// 2026.11.30 Lee startーーー 準備中の破線角度は下端（0%）へ固定 ーーー
		// Ready の閾値（TargetPercent）は達成文案の比較（bReadyMeets）にのみ使い、破線の角度には
		// 使わない。他モードは従来どおり実データへ追従する（無効時は最上端扱いのフォールバックも据え置き）
		const float DashedAngleSourcePercent = (InInput.Mode == EArmGuideMode::Ready)
			? 0.0f
			: (InInput.bTargetValid ? InInput.TargetPercent : 1.0f);
		DashedArmImage->SetRenderTransformAngle(ComputeArmAngleDeg(DashedAngleSourcePercent));
		// 2026.11.30 Lee endーーー
	}

	// ---- テキスト群（変化検出付き適用） ----
	ApplyTextIfChanged(ArrowText, ArrowGlyph, bShowArrow);
	ApplyTextIfChanged(PromptText, PromptString, true);
	ApplyTextIfChanged(TimerText, TimerString, bShowTimer);
}
// 2026.10.21 Lee endーーー

// 2026.10.22 Lee startーーー WBP テンプレート（デザイナー設定）の複写 ーーー
void UArmGuideWidget::ApplyDesignerTemplate(const UBorder* PreviewPanel, const UTextBlock* PreviewText, const UImage* PreviewArm)
{
	if (!bUsesNativeWidgetTree || !PanelBorder || !PromptBox)
	{
		return;
	}

	// ---- パネル本体：プレビュー Border の slot レイアウト（アンカー・位置寸法・アライメント）と
	//      padding をそのまま複写する。これでデザイナーが WBP で調整した配置・寸法がそのまま生きる ----
	if (PreviewPanel)
	{
		if (const UCanvasPanelSlot* PreviewSlot = Cast<UCanvasPanelSlot>(PreviewPanel->Slot))
		{
			if (UCanvasPanelSlot* PanelSlot = Cast<UCanvasPanelSlot>(PanelBorder->Slot))
			{
				PanelSlot->SetLayout(PreviewSlot->GetLayout());
			}
		}
		// 同一ローカル座標系を保つため padding も複写する
		PanelBorder->SetPadding(PreviewPanel->GetPadding());
	}

	// ---- 文字エリア：プレビュー Text の slot レイアウトを PromptBox へ複写する（3 行分の共通領域） ----
	if (PreviewText)
	{
		if (const UCanvasPanelSlot* TextSlot = Cast<UCanvasPanelSlot>(PreviewText->Slot))
		{
			if (UCanvasPanelSlot* BoxSlot = Cast<UCanvasPanelSlot>(PromptBox->Slot))
			{
				BoxSlot->SetLayout(TextSlot->GetLayout());
			}
		}
	}

	// ---- 腕 2 枚：プレビュー腕 Image の slot（アンカー・位置・寸法・アライメント）を複写する。
	//      パネル padding 複写の後に行う（座標系が揃ってから位置を写すため）。
	//      複写できないときは既定レイアウトのまま（ApplyDesignerArmLayout 内で判定・警告） ----
	// 2026.12.02 Lee startーーー デザイナーと PIE の腕レイアウト源を同一にする ーーー
	ApplyDesignerArmLayout(PreviewArm, PreviewPanel);
	// 2026.12.02 Lee endーーー

	/**
	 * @brief 提示文を領域幅で折り返すための水平幅だけの調整。
	 * @note VerticalBox 子項目の水平配置を Fill へ変える（HAlign_Center のままだと項目が内容幅へ
	 *       縮んで領域幅の折り返しにならないため）。垂直方向の既定の 3 行配分（Auto）は変更しない。
	 *       文字自体の中央寄せは SetJustification(ETextJustify::Center) で行う
	 *       （UE5.8 の UTextBlock には SetHorizontalAlignment が無いため）
	 */
	if (PromptText)
	{
		if (UVerticalBoxSlot* PromptSlot = Cast<UVerticalBoxSlot>(PromptText->Slot))
		{
			PromptSlot->SetHorizontalAlignment(HAlign_Fill);
		}
		PromptText->SetJustification(ETextJustify::Center);
	}
}
// 2026.10.22 Lee endーーー

// 2026.12.02 Lee startーーー デザイナー用プレビュー腕の slot 複写 ーーー
bool UArmGuideWidget::ApplyDesignerArmLayout(const UImage* PreviewArm, const UBorder* PreviewPanel)
{
	// 複写元・複写先のいずれかが欠けているときは何もしない（既定レイアウトのまま）
	if (!PreviewArm || !PreviewPanel || !SolidArmImage || !DashedArmImage || !GuideCanvas)
	{
		return false;
	}

	// ---- 座標系の対応確認 ----
	// 実行時の腕 2 枚は GuideCanvas（＝PanelBorder の内容キャンバス）直下にいる。複写元も
	// PreviewPanel の内容キャンバス直下でなければ、同じ Position でも表示位置がずれるため複写しない。
	// （プレビュー腕は ArmGuidePreviewSolid／ArmGuidePreviewDashed のいずれも同じ前提）
	const UCanvasPanel* PreviewCanvas = Cast<UCanvasPanel>(PreviewArm->GetParent());
	if (!PreviewCanvas || PreviewCanvas->GetParent() != PreviewPanel)
	{
		UE_LOG(LogFishing, Warning, TEXT("[ArmGuide] プレビュー腕 %s が ArmGuidePreview の内容キャンバス直下にないため腕レイアウトは複写しません（既定レイアウトを使用）"), *PreviewArm->GetName());
		return false;
	}

	// ---- slot 値の読み取り ----
	const UCanvasPanelSlot* PreviewSlot = Cast<UCanvasPanelSlot>(PreviewArm->Slot);
	if (!PreviewSlot)
	{
		UE_LOG(LogFishing, Warning, TEXT("[ArmGuide] プレビュー腕 %s に Canvas slot が無いため腕レイアウトは複写しません（既定レイアウトを使用）"), *PreviewArm->GetName());
		return false;
	}
	const FAnchors   Anchors   = PreviewSlot->GetAnchors();
	const FVector2D  Position  = PreviewSlot->GetPosition();
	const FVector2D  Size      = PreviewSlot->GetSize();
	// アライメントは slot の定位点と描画変換の回転中心を兼ねる（定位点＝回転軸）ため、原図内の pivot である 0〜1 に収まること
	const FVector2D  Alignment = PreviewSlot->GetAlignment();

	// ---- 値の検証（無効なら中途半端に複写せず既定のまま退避） ----
	if (!FMath::IsFinite(Position.X) || !FMath::IsFinite(Position.Y))
	{
		UE_LOG(LogFishing, Warning, TEXT("[ArmGuide] プレビュー腕 %s の位置が無効 (%s) のため腕レイアウトは複写しません"), *PreviewArm->GetName(), *Position.ToString());
		return false;
	}
	if (!FMath::IsFinite(Size.X) || !FMath::IsFinite(Size.Y) || Size.X <= 0.0f || Size.Y <= 0.0f)
	{
		UE_LOG(LogFishing, Warning, TEXT("[ArmGuide] プレビュー腕 %s の寸法が無効 (%s) のため腕レイアウトは複写しません"), *PreviewArm->GetName(), *Size.ToString());
		return false;
	}
	if (!FMath::IsFinite(Alignment.X) || !FMath::IsFinite(Alignment.Y) || Alignment.X < 0.0f || Alignment.X > 1.0f || Alignment.Y < 0.0f || Alignment.Y > 1.0f)
	{
		UE_LOG(LogFishing, Warning, TEXT("[ArmGuide] プレビュー腕 %s のアライメントが 0〜1 の範囲外 (%s) のため腕レイアウトは複写しません"), *PreviewArm->GetName(), *Alignment.ToString());
		return false;
	}

	// ---- 反映：設定値メンバへ書き込み、実腕 2 枚の slot を同寸・同位置・同 pivot で再構築する ----
	DesignerArmSize    = Size;
	DesignerArmAnchors = Anchors;
	ArmPivotPosition   = Position;
	ArmPivotUV         = Alignment;
	// GetArmSweep の半径（ArmPivotUV.Y × ArmDisplayHeight）が実寸法に一致するよう表示高さも合わせる
	ArmDisplayHeight   = Size.Y;

	ApplyArmImageSlot(DashedArmImage, 0);
	ApplyArmImageSlot(SolidArmImage, 1);

	UE_LOG(LogFishing, Log, TEXT("[ArmGuide] プレビュー腕 %s の slot を複写: Size=%s Pos=%s Align=%s Anchors=(%s..%s)"),
		*PreviewArm->GetName(), *Size.ToString(), *Position.ToString(), *Alignment.ToString(),
		*Anchors.Minimum.ToString(), *Anchors.Maximum.ToString());
	return true;
}
// 2026.12.02 Lee endーーー

// 2026.10.21 Lee startーーー WidgetTree 構築の実体 ーーー
namespace
{
	/** @brief WidgetTree へ指定型のウィジェットを生成して取り出す小さなヘルパー（テンプレート非依存で安全に） */
	template<typename WidgetT>
	WidgetT* ConstructTreeWidget(UWidgetTree* Tree, UClass* WidgetType, const TCHAR* WidgetName)
	{
		return Tree->ConstructWidget<WidgetT>(WidgetType, WidgetName);
	}
}

void UArmGuideWidget::BuildWidgetTree()
{
	bUsesNativeWidgetTree = true;

	// ---- ルート：全面キャンバス（挿入先ルート Canvas と同寸法になる） ----
	RootCanvas = ConstructTreeWidget<UCanvasPanel>(WidgetTree, UCanvasPanel::StaticClass(), TEXT("ArmGuideRootCanvas"));
	WidgetTree->RootWidget = RootCanvas;
	RootCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// ---- 下部パネル（背景なし）：Border は内容レイアウト用の容器としてのみ使う ----
	PanelBorder = ConstructTreeWidget<UBorder>(WidgetTree, UBorder::StaticClass(), TEXT("ArmGuidePanelBorder"));
	/**
	 * @brief 背景を一切描画しない brush 設定（フィル・描画線とも無し）。
	 * @note ユーザー指示により灰色背景を廃止。Border は可視のまま内容（腕・文字）だけを表示し、
	 *       非表示にはしない（Collapsed すると内容ごと消えるため）。padding・slot・WBP レイアウト
	 *       複写（ApplyDesignerTemplate）は従来どおり
	 */
	FSlateBrush PanelBrush;
	PanelBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
	PanelBorder->SetBrush(PanelBrush);
	PanelBorder->SetPadding(FMargin(18.0f, 14.0f));
	PanelBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	RootCanvas->AddChildToCanvas(PanelBorder);
	if (UCanvasPanelSlot* PanelSlot = Cast<UCanvasPanelSlot>(PanelBorder->Slot))
	{
		// 画面下端中央へ固定（魚の表示域を避ける）。寸法は既定値で、ArmGuidePreview テンプレートが
		// ある場合は ApplyDesignerTemplate が WBP の現在値で上書きする
		PanelSlot->SetAnchors(FAnchors(0.5f, 1.0f, 0.5f, 1.0f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		PanelSlot->SetPosition(FVector2D(0.0f, -PanelBottomMargin));
		PanelSlot->SetSize(PanelSize);
		PanelSlot->SetZOrder(0);
	}

	// ---- 内容キャンバス（腕エリア＋提示エリアの絶対配置用） ----
	GuideCanvas = ConstructTreeWidget<UCanvasPanel>(WidgetTree, UCanvasPanel::StaticClass(), TEXT("ArmGuideGuideCanvas"));
	GuideCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	PanelBorder->SetContent(GuideCanvas);

	// ---- 破線（奥）／実線（手前）の同軸 2 枚 ----
	DashedArmImage = ConstructTreeWidget<UImage>(WidgetTree, UImage::StaticClass(), TEXT("ArmGuideDashedImage"));
	DashedArmImage->SetVisibility(ESlateVisibility::Collapsed);
	ApplyArmImageSlot(DashedArmImage, 0);

	SolidArmImage = ConstructTreeWidget<UImage>(WidgetTree, UImage::StaticClass(), TEXT("ArmGuideSolidImage"));
	SolidArmImage->SetVisibility(ESlateVisibility::Collapsed);
	ApplyArmImageSlot(SolidArmImage, 1);

	// ---- 提示エリア（右側：矢印／文案／残り時間の縦積み） ----
	PromptBox = ConstructTreeWidget<UVerticalBox>(WidgetTree, UVerticalBox::StaticClass(), TEXT("ArmGuidePromptBox"));
	PromptBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	GuideCanvas->AddChildToCanvas(PromptBox);
	if (UCanvasPanelSlot* BoxSlot = Cast<UCanvasPanelSlot>(PromptBox->Slot))
	{
		// 腕エリアを除いた右側の中心へ点アンカー配置（比率はデザイナー変更可）
		const float HintCenterX = 0.5f + ArmZoneWidthRatio * 0.5f;
		const float HintWidth = PanelSize.X * (1.0f - ArmZoneWidthRatio) - 24.0f;
		BoxSlot->SetAnchors(FAnchors(HintCenterX, 0.0f, HintCenterX, 0.0f));
		BoxSlot->SetAlignment(FVector2D(0.5f, 0.0f));
		BoxSlot->SetPosition(FVector2D(0.0f, 12.0f));
		BoxSlot->SetSize(FVector2D(HintWidth, PanelSize.Y - 24.0f));
	}

	ArrowText = ConstructTreeWidget<UTextBlock>(WidgetTree, UTextBlock::StaticClass(), TEXT("ArmGuideArrowText"));
	SetupTextStyle(ArrowText, ArrowFontSize);
	PromptBox->AddChildToVerticalBox(ArrowText);
	if (UVerticalBoxSlot* ArrowSlot = Cast<UVerticalBoxSlot>(ArrowText->Slot))
	{
		ArrowSlot->SetHorizontalAlignment(HAlign_Center);
		ArrowSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
	}

	PromptText = ConstructTreeWidget<UTextBlock>(WidgetTree, UTextBlock::StaticClass(), TEXT("ArmGuidePromptText"));
	SetupTextStyle(PromptText, PromptFontSize);
	PromptText->SetAutoWrapText(true);
	PromptBox->AddChildToVerticalBox(PromptText);
	if (UVerticalBoxSlot* PromptSlot = Cast<UVerticalBoxSlot>(PromptText->Slot))
	{
		PromptSlot->SetHorizontalAlignment(HAlign_Center);
		PromptSlot->SetVerticalAlignment(VAlign_Center);
	}

	TimerText = ConstructTreeWidget<UTextBlock>(WidgetTree, UTextBlock::StaticClass(), TEXT("ArmGuideTimerText"));
	SetupTextStyle(TimerText, TimerFontSize);
	PromptBox->AddChildToVerticalBox(TimerText);
	if (UVerticalBoxSlot* TimerSlot = Cast<UVerticalBoxSlot>(TimerText->Slot))
	{
		TimerSlot->SetHorizontalAlignment(HAlign_Center);
		TimerSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 0.0f));
	}

	// パネル全体は入力を透過させる（判定系・レーザー操作に触れない純表示のため）
	SetVisibility(ESlateVisibility::Collapsed);

	// 2026.12.01 Lee startーーー 埋め込み指定が先に来ていた場合は構築後に反映する ーーー
	if (bEmbedded)
	{
		ApplyEmbeddedLayoutToTree();
	}
	// 2026.12.01 Lee endーーー
}

void UArmGuideWidget::ApplyArmImageSlot(UImage* ArmImage, int32 ZOrder)
{
	if (!ArmImage || !GuideCanvas)
	{
		return;
	}

	// 原図の縦横比を実テクスチャから取り、表示幅を自動算出する（引き伸ばし禁止のため）
	float SourceW = 958.0f;
	float SourceH = 1642.0f;
	if (ArmTexture)
	{
		const float TexW = static_cast<float>(ArmTexture->GetSurfaceWidth());
		const float TexH = static_cast<float>(ArmTexture->GetSurfaceHeight());
		if (TexW > 1.0f && TexH > 1.0f)
		{
			SourceW = TexW;
			SourceH = TexH;
		}
	}
	// 2026.12.02 Lee startーーー デザイナーのプレビュー腕 slot の寸法を最優先にする ーーー
	// 複写済み（DesignerArmSize が有効）なら縦横ともその値を使い、デザイナーでの寸法調整が
	// PIE でそのまま生きる。未複写時は従来どおり表示高さから縦横比で自動算出する
	FVector2D ArmSize = DesignerArmSize;
	if (ArmSize.X <= 0.0f || ArmSize.Y <= 0.0f)
	{
		ArmSize = FVector2D(ArmDisplayHeight * (SourceW / SourceH), ArmDisplayHeight);
	}
	// 2026.12.02 Lee endーーー

	UCanvasPanelSlot* ArmSlot = GuideCanvas->AddChildToCanvas(ArmImage);
	// 点アンカー(0,0)＋位置＝内容領域内の pivot 座標。アライメントを pivot UV にすると
	// フィット中心がその座標へ固定され、25〜125 度の全回転で alpha 包囲計算どおりの
	// 範囲に収まる（実線・破線とも同一 pivot で形が一致する）。
	// 2026.12.02：アンカーはプレビュー腕 slot から複写した値（未複写時は点アンカー (0,0)）
	ArmSlot->SetAnchors(DesignerArmAnchors);
	ArmSlot->SetAlignment(ArmPivotUV);
	ArmSlot->SetPosition(ArmPivotPosition);
	ArmSlot->SetSize(ArmSize);
	ArmSlot->SetZOrder(ZOrder);

	// 描画変換の回転中心も同じ pivot へ揃える
	ArmImage->SetRenderTransformPivot(ArmPivotUV);
	ArmImage->SetRenderTransformAngle(0.0f);
}
// 2026.10.21 Lee endーーー

// 2026.10.21 Lee startーーー 補助処理 ーーー
void UArmGuideWidget::SetupTextStyle(UTextBlock* Text, float FontSize) const
{
	if (!Text)
	{
		return;
	}
	// エンジン内蔵サンセリフ（Roboto）の太字スタイル。動的フォントサイズはこれまでどおり反映する
	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FMath::RoundToInt32(FontSize));
	// 日本語は既定フォントのフォールバック描画のため、文字色と同色（白）の 1px アウトラインで
	// 縁を太くし、仮名まで確実に太く見せる（黒縁ではない）
	Font.OutlineSettings.OutlineSize = 1;
	Font.OutlineSettings.OutlineColor = FLinearColor(PanelTextColor);
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(PanelTextColor));
	Text->SetVisibility(ESlateVisibility::Collapsed);
}

float UArmGuideWidget::ComputeArmAngleDeg(float Percent) const
{
	// 原図直立＝0 度。UMG の RenderAngle（時計回り正）へ「125 - 100 * Clamp(p, 0, 1)」を
	// そのまま描画角として使う（符号変換なし）
	const float ClampedPercent = FMath::Clamp(Percent, 0.0f, 1.0f);
	return ArmAngleAtZeroPercent + (ArmAngleAtOnePercent - ArmAngleAtZeroPercent) * ClampedPercent;
}

void UArmGuideWidget::SetPanelVisible(bool bVisible)
{
	const ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	if (GetVisibility() != NewVisibility)
	{
		SetVisibility(NewVisibility);
	}
}

void UArmGuideWidget::ApplyTextIfChanged(UTextBlock* Text, const FText& NewText, bool bVisible)
{
	if (!Text)
	{
		return;
	}
	const ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	if (Text->GetVisibility() != NewVisibility)
	{
		Text->SetVisibility(NewVisibility);
	}
	if (!Text->GetText().EqualTo(NewText))
	{
		Text->SetText(NewText);
	}
}
// 2026.10.21 Lee endーーー

// 2026.12.01 Lee startーーー 親 Widget への埋め込み（チュートリアルパネル用） ーーー
void UArmGuideWidget::ApplyEmbeddedLayout(const FArmGuideEmbeddedLayout& InLayout)
{
	EmbeddedLayout = InLayout;
	bEmbedded = true;

	// 腕 2 枚の寸法・配置の元になる設定値を上書きする（ApplyArmImageSlot が参照する）
	ArmDisplayHeight = FMath::Max(InLayout.ArmDisplayHeight, 1.0f);
	ArmPivotPosition = InLayout.ArmPivotPosition;
	// 2026.12.02 Lee startーーー 埋め込み先の寸法を優先するためデザイナー複写値を解除 ーーー
	// 埋め込みレイアウトでは親 Widget が腕の寸法・位置を決めるため、WBP プレビューから複写した
	// 値が残っていると ApplyArmImageSlot がそれを優先してしまう。ここで未適用へ戻す
	DesignerArmSize = FVector2D::ZeroVector;
	DesignerArmAnchors = FAnchors(0.0f, 0.0f, 0.0f, 0.0f);
	// 2026.12.02 Lee endーーー

	// WidgetTree が未構築のときは触れない（BuildWidgetTree の末尾で反映される）
	if (PanelBorder)
	{
		ApplyEmbeddedLayoutToTree();
	}
}

bool UArmGuideWidget::ComputeArmTipLocalPosition(float Percent, FVector2D& OutPosition) const
{
	FVector2D Pivot = FVector2D::ZeroVector;
	float Radius = 0.0f;
	float StartAngleDeg = 0.0f;
	float EndAngleDeg = 0.0f;
	if (!GetArmSweep(Pivot, Radius, StartAngleDeg, EndAngleDeg))
	{
		return false;
	}

	// 角度は本編と同一写像（ComputeArmAngleDeg）。描画角は時計回り正のため方向は (sin, -cos)
	const float AngleRad = FMath::DegreesToRadians(ComputeArmAngleDeg(Percent));
	OutPosition = Pivot + FVector2D(FMath::Sin(AngleRad), -FMath::Cos(AngleRad)) * Radius;
	return true;
}

bool UArmGuideWidget::GetArmSweep(FVector2D& OutPivot, float& OutRadius, float& OutStartAngleDeg, float& OutEndAngleDeg) const
{
	if (!SolidArmImage || ArmDisplayHeight <= 0.0f)
	{
		return false;
	}

	OutPivot = ArmPivotPosition;
	// 回転軸から手先（原図の上端）までの距離。pivot の U 方向のずれは腕幅の 3% 程度で無視できるため V のみ使う
	OutRadius = ArmPivotUV.Y * ArmDisplayHeight;
	OutStartAngleDeg = ArmAngleAtZeroPercent;
	OutEndAngleDeg = ArmAngleAtOnePercent;
	return true;
}

void UArmGuideWidget::ApplyEmbeddedLayoutToTree()
{
	if (!PanelBorder || !GuideCanvas || !PromptBox || !SolidArmImage || !DashedArmImage)
	{
		return;
	}

	// パネルを親 Widget の全面へ広げる（余白 0・アライメントなしで座標系を親に揃える）
	if (UCanvasPanelSlot* PanelSlot = Cast<UCanvasPanelSlot>(PanelBorder->Slot))
	{
		PanelSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		PanelSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		PanelSlot->SetOffsets(FMargin(0.0f));
		PanelSlot->SetZOrder(0);
	}

	// 背景を描かず余白もなくす（親 Widget のローカル座標をそのまま使う）
	FSlateBrush NoDrawBrush;
	NoDrawBrush.DrawAs = ESlateBrushDrawType::NoDrawType;
	PanelBorder->SetBrush(NoDrawBrush);
	PanelBorder->SetPadding(FMargin(0.0f));

	// 文案エリア（矢印・文案・残り時間）は親 Widget が持つため畳む
	PromptBox->SetVisibility(ESlateVisibility::Collapsed);

	// 腕 2 枚を新しい寸法・位置へ再配置する（同寸・同 pivot で重ねる規則は本編どおり）
	ApplyArmImageSlot(DashedArmImage, 0);
	ApplyArmImageSlot(SolidArmImage, 1);
}
// 2026.12.01 Lee endーーー
