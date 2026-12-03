// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/widget/FishingTutorialPanelWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Lee/widget/ArmGuideWidget.h"
#include "Lee/widget/RpmGaugeWidget.h"
#include "Lee/widget/TutorialPedalTrainerWidget.h"
#include "Rendering/DrawElements.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"
#include "UObject/ConstructorHelpers.h"
#include "VRFishingLog.h"

namespace
{
	/**
	 * @brief 円（半高さ半径の角丸矩形）を描くブラシを作る。塗りは白で作り、色はコントロール側で毎回乗せる
	 * @param InOutlineColor 輪郭色（InOutlineWidth が 0 なら描かれない）
	 * @param InOutlineWidth 輪郭の線幅 [px]
	 */
	FSlateBrush MakeCircleBrush(const FLinearColor& InOutlineColor = FLinearColor::Transparent, float InOutlineWidth = 0.0f)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.ImageSize = FVector2f(16.0f, 16.0f);
		Brush.TintColor = FSlateColor(FLinearColor::White);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		Brush.OutlineSettings.Color = FSlateColor(InOutlineColor);
		Brush.OutlineSettings.Width = InOutlineWidth;
		return Brush;
	}

	/**
	 * @brief 角丸矩形を描くブラシを作る。
	 * @param InCornerRadius 角丸半径 [px]
	 * @param InFillColor 塗り色
	 * @param InOutlineColor 輪郭色（InOutlineWidth が 0 なら描かれない）
	 * @param InOutlineWidth 輪郭の線幅 [px]
	 */
	FSlateBrush MakeRoundedBrush(float InCornerRadius, const FLinearColor& InFillColor, const FLinearColor& InOutlineColor, float InOutlineWidth)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.ImageSize = FVector2f(16.0f, 16.0f);
		Brush.TintColor = FSlateColor(InFillColor);
		Brush.OutlineSettings.CornerRadii = FVector4(InCornerRadius, InCornerRadius, InCornerRadius, InCornerRadius);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		Brush.OutlineSettings.Color = FSlateColor(InOutlineColor);
		Brush.OutlineSettings.Width = InOutlineWidth;
		return Brush;
	}

	/** @brief 緩入緩出（0〜1 を滑らかな S 字でつなぐ。カードと円点の動きに使う） */
	float SmoothEase(float InValue)
	{
		const float T = FMath::Clamp(InValue, 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}
}

// ==================== UTutorialGuideTrackWidget（手先の軌道弧） ====================

void UTutorialGuideTrackWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 根が無い Widget は描画されないため、子を持たないキャンバスを置く
	EnsureRootCanvas();
}

TSharedRef<SWidget> UTutorialGuideTrackWidget::RebuildWidget()
{
	// エディタの預覧では有効な PlayerContext が無く NativeOnInitialized が呼ばれない。
	// Super が根を読む前に根を保証する（冪等。ゲーム中は NativeOnInitialized 済みで何もしない）
	if (!WidgetTree)
	{
		Initialize();
	}
	EnsureRootCanvas();
	return Super::RebuildWidget();
}

void UTutorialGuideTrackWidget::EnsureRootCanvas()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TrackRoot"));
	}
}

int32 UTutorialGuideTrackWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	if (ArcRadius <= 0.0f || ArcThickness <= 0.0f || ArcColor.A <= 0.0f)
	{
		return BaseLayer;
	}

	// 親 Widget と同じローカル座標（親の全面へ広げてある）で弧を折れ線近似する。
	// 描画角は UMG と同じく 0=真上・時計回り正のため、方向は (sin, -cos)
	constexpr int32 SegmentCount = 28;
	const float SweepDeg = ArcEndAngleDeg - ArcStartAngleDeg;
	const float PivotX = static_cast<float>(ArcPivot.X);
	const float PivotY = static_cast<float>(ArcPivot.Y);

	TArray<FVector2f> Points;
	Points.Reserve(SegmentCount + 1);
	for (int32 Index = 0; Index <= SegmentCount; ++Index)
	{
		const float AngleRad = FMath::DegreesToRadians(ArcStartAngleDeg + SweepDeg * (static_cast<float>(Index) / static_cast<float>(SegmentCount)));
		Points.Add(FVector2f(PivotX + FMath::Sin(AngleRad) * ArcRadius, PivotY - FMath::Cos(AngleRad) * ArcRadius));
	}

	FSlateDrawElement::MakeLines(OutDrawElements, BaseLayer, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, ArcColor, true, ArcThickness);
	return BaseLayer + 1;
}

void UTutorialGuideTrackWidget::SetArc(const FVector2D& InPivot, float InRadius, float InStartAngleDeg, float InEndAngleDeg)
{
	ArcPivot = InPivot;
	ArcRadius = InRadius;
	ArcStartAngleDeg = InStartAngleDeg;
	ArcEndAngleDeg = InEndAngleDeg;
}

void UTutorialGuideTrackWidget::SetStyle(const FLinearColor& InColor, float InThickness)
{
	ArcColor = InColor;
	ArcThickness = InThickness;
}

// ==================== UTutorialArrowGlyphWidget（方向矢印） ====================

void UTutorialArrowGlyphWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 根が無い Widget は描画されないため、子を持たないキャンバスを置く
	EnsureRootCanvas();
}

TSharedRef<SWidget> UTutorialArrowGlyphWidget::RebuildWidget()
{
	// エディタの預覧では有効な PlayerContext が無く NativeOnInitialized が呼ばれない。
	// Super が根を読む前に根を保証する（冪等。ゲーム中は NativeOnInitialized 済みで何もしない）
	if (!WidgetTree)
	{
		Initialize();
	}
	EnsureRootCanvas();
	return Super::RebuildWidget();
}

void UTutorialArrowGlyphWidget::EnsureRootCanvas()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ArrowGlyphRoot"));
	}
}

int32 UTutorialArrowGlyphWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	if (GlyphColor.A <= 0.0f)
	{
		return BaseLayer;
	}

	// プレビュー確定形状の下書き座標（32 単位系・上向き。Y は UMG と同じく上が負）
	static const FVector2f UnitPoints[9] = {
		FVector2f(0.0f, -10.0f), FVector2f(9.0f, -1.0f), FVector2f(8.5f, 0.6f),
		FVector2f(3.2f, 0.6f), FVector2f(3.2f, 9.5f), FVector2f(-3.2f, 9.5f),
		FVector2f(-3.2f, 0.6f), FVector2f(-8.5f, 0.6f), FVector2f(-9.0f, -1.0f) };
	constexpr int32 CornerCount = 9;

	// 下書きの外接矩形から中心と高さを求める（元の原点は形状中心ではないため合わせに使う）
	FVector2f UnitMin = UnitPoints[0];
	FVector2f UnitMax = UnitPoints[0];
	for (int32 PointIndex = 1; PointIndex < CornerCount; ++PointIndex)
	{
		UnitMin = FVector2f(FMath::Min(UnitMin.X, UnitPoints[PointIndex].X), FMath::Min(UnitMin.Y, UnitPoints[PointIndex].Y));
		UnitMax = FVector2f(FMath::Max(UnitMax.X, UnitPoints[PointIndex].X), FMath::Max(UnitMax.Y, UnitPoints[PointIndex].Y));
	}
	const FVector2f UnitCenter = (UnitMin + UnitMax) * 0.5f;
	const float UnitHeight = FMath::Max(UnitMax.Y - UnitMin.Y, 1.0f);

	// 形状の高さが箱の短辺 × BoxFillRatio になるよう等倍で収め、外接矩形の幾何中心へ置く。
	// 下向きは同じ形状の縦の鏡像（中心 Y で反転）
	const FVector2f LocalSize = AllottedGeometry.GetLocalSize();
	const float BoxSide = FMath::Min(LocalSize.X, LocalSize.Y);
	const float ShapeScale = (BoxSide * FMath::Clamp(BoxFillRatio, 0.05f, 1.0f)) / UnitHeight;
	const float CenterX = LocalSize.X * 0.5f;
	const float CenterY = LocalSize.Y * 0.5f;
	const auto ToLocal = [&](const FVector2f& UnitPoint)
	{
		FVector2f Relative = UnitPoint - UnitCenter;
		if (!bPointUp)
		{
			Relative.Y = -Relative.Y;
		}
		return FVector2f(CenterX + Relative.X * ShapeScale, CenterY + Relative.Y * ShapeScale);
	};

	// 各角を二次ベジェで丸める（両辺から CornerRoundness の割合で切り取り、5 分割の折れ線で近似）
	const float TrimT = FMath::Clamp(CornerRoundness, 0.0f, 0.45f);
	constexpr int32 ArcSegments = 5;
	TArray<FVector2f> Outline;
	Outline.Reserve(CornerCount * (ArcSegments + 1));
	for (int32 CornerIndex = 0; CornerIndex < CornerCount; ++CornerIndex)
	{
		const FVector2f& Prev = UnitPoints[(CornerIndex + CornerCount - 1) % CornerCount];
		const FVector2f& Current = UnitPoints[CornerIndex];
		const FVector2f& Next = UnitPoints[(CornerIndex + 1) % CornerCount];
		const FVector2f TrimStart = Current + (Prev - Current) * TrimT;
		const FVector2f TrimEnd = Current + (Next - Current) * TrimT;
		for (int32 SegmentIndex = 0; SegmentIndex <= ArcSegments; ++SegmentIndex)
		{
			const float T = static_cast<float>(SegmentIndex) / static_cast<float>(ArcSegments);
			const FVector2f OnStartEdge = TrimStart + (Current - TrimStart) * T;
			const FVector2f OnEndEdge = Current + (TrimEnd - Current) * T;
			Outline.Add(ToLocal(OnStartEdge + (OnEndEdge - OnStartEdge) * T));
		}
	}

	// 白 Brush を色乗算で塗る。頂点は形状内部の中心 1 点＋外周で、扇形索引で埋める
	// （この矢印は中心を含む星形多角形なので凹み部も正しく埋まる）
	const FSlateBrush* WhiteBrush = FAppStyle::GetBrush(TEXT("WhiteBrush"));
	if (!WhiteBrush)
	{
		return BaseLayer;
	}

	const FColor VertexColor = GlyphColor.ToFColor(false);
	TArray<FSlateVertex> Verts;
	Verts.Reserve(Outline.Num() + 1);
	Verts.AddZeroed();
	Verts[0].Position = FVector2f(AllottedGeometry.LocalToAbsolute(FVector2D(CenterX, CenterY)));
	Verts[0].Color = VertexColor;
	for (const FVector2f& Point : Outline)
	{
		const int32 NewIndex = Verts.AddZeroed();
		Verts[NewIndex].Position = FVector2f(AllottedGeometry.LocalToAbsolute(FVector2D(Point)));
		Verts[NewIndex].Color = VertexColor;
	}

	TArray<SlateIndex> Indexes;
	Indexes.Reserve(Outline.Num() * 3);
	const int32 OutlineCount = Outline.Num();
	for (int32 PointIndex = 1; PointIndex <= OutlineCount; ++PointIndex)
	{
		Indexes.Add(0);
		Indexes.Add(PointIndex);
		Indexes.Add(PointIndex + 1 > OutlineCount ? 1 : PointIndex + 1);
	}

	FSlateDrawElement::MakeCustomVerts(OutDrawElements, BaseLayer, WhiteBrush->GetRenderingResource(), Verts, Indexes, nullptr, 0, 0);
	return BaseLayer + 1;
}

void UTutorialArrowGlyphWidget::SetPointUp(bool bInPointUp)
{
	bPointUp = bInPointUp;
}

void UTutorialArrowGlyphWidget::SetStyle(const FLinearColor& InColor, float InCornerRoundness)
{
	GlyphColor = InColor;
	CornerRoundness = InCornerRoundness;
}

// ==================== UFishingTutorialPanelWidget ====================

UFishingTutorialPanelWidget::UFishingTutorialPanelWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 回転計は正式 HUD と同じ Blueprint クラス（/Game/UI/WBP_RpmGauge）を硬参照で読み込む（cook 収録を保証するため）
	static ConstructorHelpers::FClassFinder<URpmGaugeWidget> GaugeFinder(TEXT("/Game/UI/WBP_RpmGauge"));
	if (GaugeFinder.Succeeded())
	{
		RpmGaugeClass = GaugeFinder.Class;
	}

	// 腕は既定ではネイティブクラスをそのまま使う（子 Blueprint で差し替えられる）
	ArmGuideClass = UArmGuideWidget::StaticClass();

	// ペダル機体も既定ではネイティブクラスをそのまま使う（子 Blueprint で配色・寸法を差し替えられる）
	PedalTrainerClass = UTutorialPedalTrainerWidget::StaticClass();
}

void UFishingTutorialPanelWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (!WidgetTree)
	{
		return;
	}

	if (WidgetTree->RootWidget)
	{
		// 子 Blueprint がデザイナーでルートを持つ：木は作り直さず、コントロール名で結び付ける
		//（エディタの預覧インスタンスではここは呼ばれないため NativePreConstruct からも同じ確定を行う）
		EnsureDesignerComponents();
		return;
	}

	// ネイティブ回帰：従来どおり WidgetTree を自己構築する
	BuildWidgetTree();
	ApplyTextStyles();
	ApplyLayout(DesignSize);
}

void UFishingTutorialPanelWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	// エディタ（WBP デザイナー・レベルビューポート）では NativeOnInitialized が呼ばれないため、子 Blueprint の
	// ルートがあり、かつネイティブ自己構築（RootCanvas 作り済み）でなければここで結び付ける。
	// デザイナーが木を差し替えたあとの再構築でも、動的部品が木から外れていたら作り直す
	const bool bHasBlueprintRoot = WidgetTree && WidgetTree->RootWidget;
	const bool bNativeTreeBuilt = RootCanvas != nullptr;
	if (bHasBlueprintRoot && (bDesignerLayout || !bNativeTreeBuilt) && (!bDesignerComponentsCreated || !AreDesignerComponentsAttached()))
	{
		bDesignerComponentsCreated = false;
		EnsureDesignerComponents();
	}

#if WITH_EDITOR
	if (IsEditorPreviewContext())
	{
		// 預覧サンプルは設計時間（IsDesignTime）のインスタンスにだけ出す。
		// レベルビューポートでは Designing フラグが PreConstruct の後に立つため、適用は Ticker 側で行う
		StartDesignTimeTicker();
		if (IsDesignTime())
		{
			ApplyPreviewSample(PreviewMode);
		}
	}
#endif
}

void UFishingTutorialPanelWidget::NativeDestruct()
{
	Super::NativeDestruct();

#if WITH_EDITOR
	if (DesignTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(DesignTickerHandle);
		DesignTickerHandle.Reset();
	}
#endif
}

void UFishingTutorialPanelWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (bDesignerLayout)
	{
		// Designer 結び付け：通常コントロールは触らず、動的部品の配置だけを実寸に追従させる
		AppliedLocalSize = MyGeometry.GetLocalSize();
		UpdateDesignerDynamicLayout();
	}
	else
	{
		// 倍率はフォント以外の寸法に効くため、描画寸法が変わったときだけやり直せばよい
		const FVector2D LocalSize = MyGeometry.GetLocalSize();
		if (!LocalSize.Equals(AppliedLocalSize, 0.5f))
		{
			ApplyLayout(LocalSize);
		}
	}

	// 方向矢印バッジの軽押しは出て戻るだけの短い動きのため、ここで毎フレーム進める
	UpdateGuideNudge(InDeltaTime);
}

void UFishingTutorialPanelWidget::BuildWidgetTree()
{
	UWidgetTree* Tree = WidgetTree;
	if (!Tree)
	{
		return;
	}

	// 重なり順は「背景 → 舞台 → 軌道弧 → 回転計の面部 → 目標線 → 腕 → 回転計 → マーカー → 文字 → カード → 円点」
	// 指定型のコントロールを WidgetTree へ生成する
	auto Make = [Tree](UClass* InClass, const TCHAR* InName) -> UWidget*
	{
		return Tree->ConstructWidget<UWidget>(InClass, FName(InName));
	};

	RootCanvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TutorialRootCanvas"));
	Tree->RootWidget = RootCanvas;
	RootCanvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	// ルートキャンバスへ載せる（既定は「原点アンカー・中心合わせ」。位置と寸法は ApplyLayout で決める）
	auto AddToRoot = [this](UWidget* InWidget, int32 InZOrder) -> UWidget*
	{
		if (!InWidget || !RootCanvas)
		{
			return InWidget;
		}
		if (UCanvasPanelSlot* Slot = RootCanvas->AddChildToCanvas(InWidget))
		{
			Slot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			Slot->SetAlignment(FVector2D(0.5f, 0.5f));
			Slot->SetAutoSize(false);
			Slot->SetZOrder(InZOrder);
		}
		return InWidget;
	};

	// --- 背景（独立コントロール） ---
	BackgroundBorder = Cast<UBorder>(AddToRoot(Make(UBorder::StaticClass(), TEXT("TutorialBackground")), 0));

	// --- 舞台（角丸の領域と中央の装飾円） ---
	StageAreaBorder = Cast<UBorder>(AddToRoot(Make(UBorder::StaticClass(), TEXT("TutorialStageArea")), 1));
	StageCircleBorder = Cast<UBorder>(AddToRoot(Make(UBorder::StaticClass(), TEXT("TutorialStageCircle")), 2));

	// --- 手先の軌道弧（自前描画） ---
	GuideTrack = CreateWidget<UTutorialGuideTrackWidget>(this);
	AddToRoot(GuideTrack, 3);
	if (GuideTrack)
	{
		GuideTrack->SetStyle(TrackColor, TrackThickness);
		GuideTrack->SetVisibility(ESlateVisibility::Collapsed);
	}

	// --- ペダル機体（リール段だけ出す自前描画の機体アニメ。軌道弧とは段が排他的なので同じ面へ置く） ---
	if (PedalTrainerClass)
	{
		const TSubclassOf<UTutorialPedalTrainerWidget> TrainerClass = PedalTrainerClass;
		PedalTrainer = CreateWidget<UTutorialPedalTrainerWidget>(this, TrainerClass);
		AddToRoot(PedalTrainer, 3);
		if (PedalTrainer)
		{
			PedalTrainer->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// --- 回転計の面部 ---
	GaugeFaceBorder = Cast<UBorder>(AddToRoot(Make(UBorder::StaticClass(), TEXT("TutorialGaugeFace")), 4));

	// --- 目標線 ---
	TargetLineImage = Cast<UImage>(AddToRoot(Make(UImage::StaticClass(), TEXT("TutorialTargetLine")), 5));
	if (TargetLineImage)
	{
		TargetLineImage->SetBrush(MakeRoundedBrush(TargetLineThickness * 0.5f, FLinearColor::White, FLinearColor::Transparent, 0.0f));
		TargetLineImage->SetColorAndOpacity(TargetLineColor);
		TargetLineImage->SetVisibility(ESlateVisibility::Collapsed);
	}

	// --- 腕ガイド（既存クラスを埋め込む。座標系を親へ合わせるために全面へ広げる） ---
	if (ArmGuideClass)
	{
		ArmGuide = CreateWidget<UArmGuideWidget>(this, ArmGuideClass);
		AddToRoot(ArmGuide, 6);
	}

	// --- 回転計（既存クラスを埋め込む。所有 Player から生成して正式 Pawn を見えるようにする） ---
	if (RpmGaugeClass)
	{
		const TSubclassOf<UUserWidget> GaugeClass = RpmGaugeClass;
		RpmGauge = CreateWidget<URpmGaugeWidget>(GetOwningPlayer(), GaugeClass);
		if (RpmGauge)
		{
			AddToRoot(RpmGauge, 7);
			ApplyGaugeStyle();
			RpmGauge->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			UE_LOG(LogFishing, Warning, TEXT("[TutorialPanel] 回転計 Widget の生成に失敗しました（回転計なしで動作します）"));
		}
	}

	// --- 端マーカー（下・上） ---
	const float MarkerOutline = 2.0f;
	MarkerLowerImage = Cast<UImage>(AddToRoot(Make(UImage::StaticClass(), TEXT("TutorialMarkerLower")), 8));
	MarkerUpperImage = Cast<UImage>(AddToRoot(Make(UImage::StaticClass(), TEXT("TutorialMarkerUpper")), 8));
	for (UImage* Marker : { MarkerLowerImage.Get(), MarkerUpperImage.Get() })
	{
		if (Marker)
		{
			Marker->SetBrush(MakeCircleBrush(MarkerOutlineColor, MarkerOutline));
			Marker->SetColorAndOpacity(MarkerColor);
			Marker->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// --- 連続達成ドット 2 個 ---
	StreakDotA = Cast<UImage>(AddToRoot(Make(UImage::StaticClass(), TEXT("TutorialStreakDotA")), 8));
	StreakDotB = Cast<UImage>(AddToRoot(Make(UImage::StaticClass(), TEXT("TutorialStreakDotB")), 8));
	for (UImage* Dot : { StreakDotA.Get(), StreakDotB.Get() })
	{
		if (Dot)
		{
			Dot->SetBrush(MakeCircleBrush());
			Dot->SetColorAndOpacity(StreakDotOffColor);
			Dot->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// --- 方向矢印バッジ（円の器）と、その幾何中心へ重ねる自前描画の矢印（フォントの行高に依存しない） ---
	ArrowBadge = Cast<UBorder>(AddToRoot(Make(UBorder::StaticClass(), TEXT("TutorialArrowBadge")), 9));
	if (ArrowBadge)
	{
		ArrowBadge->SetVisibility(ESlateVisibility::Collapsed);
	}
	ArrowGlyph = CreateWidget<UTutorialArrowGlyphWidget>(this);
	AddToRoot(ArrowGlyph, 10);
	if (ArrowGlyph)
	{
		ArrowGlyph->SetStyle(ArrowColor, ArrowCornerRoundness);
		ArrowGlyph->SetVisibility(ESlateVisibility::Collapsed);
	}

	// --- 回転計のラベルと段タイトル ---
	GaugeLabelText = Cast<UTextBlock>(AddToRoot(Make(UTextBlock::StaticClass(), TEXT("TutorialGaugeLabel")), 9));
	TitleText = Cast<UTextBlock>(AddToRoot(Make(UTextBlock::StaticClass(), TEXT("TutorialTitle")), 10));
	for (UTextBlock* Label : { GaugeLabelText.Get(), TitleText.Get() })
	{
		if (Label)
		{
			Label->SetVisibility(ESlateVisibility::Collapsed);
			if (UCanvasPanelSlot* LabelSlot = Cast<UCanvasPanelSlot>(Label->Slot))
			{
				LabelSlot->SetAutoSize(true);
			}
		}
	}

	// --- 示範／練習モードバッジ（右肩の丸角ラベル。GameMode が段の進行に合わせて出し替える） ---
	ModeBadgeBorder = Cast<UBorder>(AddToRoot(Make(UBorder::StaticClass(), TEXT("ModeBadgeBorder")), 11));
	ModeBadgeText = Cast<UTextBlock>(Make(UTextBlock::StaticClass(), TEXT("ModeBadgeText")));
	if (ModeBadgeBorder && ModeBadgeText)
	{
		ModeBadgeBorder->SetContent(ModeBadgeText);
		// 文字は器の中央へ置く（左右に少し余白を残し、折り返さない 1 行表示にする）
		if (UBorderSlot* BadgeSlot = Cast<UBorderSlot>(ModeBadgeText->Slot))
		{
			BadgeSlot->SetHorizontalAlignment(HAlign_Center);
			BadgeSlot->SetVerticalAlignment(VAlign_Center);
			BadgeSlot->SetPadding(FMargin(6.0f, 4.0f, 6.0f, 4.0f));
		}
		ModeBadgeBorder->SetVisibility(ESlateVisibility::Collapsed);
	}

	// --- プロンプトカード（器 → 影＋本体 → 文字 2 行） ---
	USizeBox* CardBox = Cast<USizeBox>(AddToRoot(Make(USizeBox::StaticClass(), TEXT("TutorialPromptCardRoot")), 12));
	PromptCardRoot = CardBox;
	PromptCardShadow = Cast<UBorder>(Make(UBorder::StaticClass(), TEXT("TutorialPromptCardShadow")));
	PromptCard = Cast<UBorder>(Make(UBorder::StaticClass(), TEXT("TutorialPromptCard")));
	UOverlay* CardOverlay = Cast<UOverlay>(Make(UOverlay::StaticClass(), TEXT("TutorialPromptOverlay")));
	if (CardBox && CardOverlay && PromptCardShadow && PromptCard)
	{
		CardBox->SetContent(CardOverlay);

		// 影は本体の分だけ下へずらして敷き、本体がその上に載る（重なりは本体が隠す）
		if (UOverlaySlot* ShadowSlot = CardOverlay->AddChildToOverlay(PromptCardShadow))
		{
			ShadowSlot->SetPadding(FMargin(0.0f, PromptCardShadowOffset, 0.0f, 0.0f));
			ShadowSlot->SetHorizontalAlignment(HAlign_Fill);
			ShadowSlot->SetVerticalAlignment(VAlign_Fill);
		}
		if (UOverlaySlot* CardSlot = CardOverlay->AddChildToOverlay(PromptCard))
		{
			CardSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, PromptCardShadowOffset));
			CardSlot->SetHorizontalAlignment(HAlign_Fill);
			CardSlot->SetVerticalAlignment(VAlign_Fill);
		}

		PromptCardShadow->SetBrush(MakeRoundedBrush(PromptCardCornerRadius, PromptCardShadowColor, FLinearColor::Transparent, 0.0f));
		PromptCard->SetBrush(MakeRoundedBrush(PromptCardCornerRadius, PromptCardColor, PromptCardOutlineColor, 2.0f));
		PromptCard->SetPadding(PromptCardPadding);

		PromptHeadlineText = Cast<UTextBlock>(Make(UTextBlock::StaticClass(), TEXT("TutorialPromptHeadline")));
		PromptSubtitleText = Cast<UTextBlock>(Make(UTextBlock::StaticClass(), TEXT("TutorialPromptSubtitle")));
		UVerticalBox* PromptTextBox = Cast<UVerticalBox>(Make(UVerticalBox::StaticClass(), TEXT("TutorialPromptText")));
		PromptCard->SetContent(PromptTextBox);

		// 縦 2 段を見出し:説明文 = 0.8:1.2 で配分して説明文に 2 行分の高さを残し、それぞれの領域の中央へ文字を置く（説明文は端末幅で折り返す）
		const float RowShares[2] = { PromptCardHeadlineShare, FMath::Max(2.0f - PromptCardHeadlineShare, 0.2f) };
		UTextBlock* Rows[2] = { PromptHeadlineText, PromptSubtitleText };
		for (int32 RowIndex = 0; RowIndex < 2; ++RowIndex)
		{
			UTextBlock* Row = Rows[RowIndex];
			Row->SetAutoWrapText(true);
			if (UVerticalBoxSlot* RowSlot = PromptTextBox->AddChildToVerticalBox(Row))
			{
				RowSlot->SetHorizontalAlignment(HAlign_Fill);
				RowSlot->SetVerticalAlignment(VAlign_Center);
				RowSlot->SetPadding(FMargin(0.0f));
				FSlateChildSize RowSize(ESlateSizeRule::Fill);
				RowSize.Value = RowShares[RowIndex];
				RowSlot->SetSize(RowSize);
			}
		}

		// 出現アニメは中心を軸に拡縮する
		CardBox->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		CardBox->SetVisibility(ESlateVisibility::Collapsed);
	}

	// --- 散開する装飾円点 3 個（それぞれ独立したコントロール） ---
	SparkDot1 = Cast<UImage>(AddToRoot(Make(UImage::StaticClass(), TEXT("TutorialSparkDot1")), 13));
	SparkDot2 = Cast<UImage>(AddToRoot(Make(UImage::StaticClass(), TEXT("TutorialSparkDot2")), 13));
	SparkDot3 = Cast<UImage>(AddToRoot(Make(UImage::StaticClass(), TEXT("TutorialSparkDot3")), 13));
	for (UImage* Spark : { SparkDot1.Get(), SparkDot2.Get(), SparkDot3.Get() })
	{
		if (Spark)
		{
			Spark->SetBrush(MakeCircleBrush());
			Spark->SetColorAndOpacity(SparkDotColor);
			Spark->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UFishingTutorialPanelWidget::ApplyLayout(const FVector2D& InLocalSize)
{
	if (bDesignerLayout)
	{
		// Designer 結び付け：通常コントロールの位置・寸法には触れない。描画寸法は動的部品の倍率の代用基準にするだけ
		AppliedLocalSize = InLocalSize;
		LastDesignerArmSpaceSize = FVector2D::ZeroVector;
		LastDesignerGaugeSpaceSize = FVector2D::ZeroVector;
		UpdateDesignerDynamicLayout();
		return;
	}

	if (!RootCanvas || InLocalSize.X <= 1.0f || InLocalSize.Y <= 1.0f)
	{
		return;
	}
	if (InLocalSize.Equals(AppliedLocalSize, 0.5f))
	{
		return;
	}

	// 設計寸法から等倍率を求める（縦横の小さい方に合わせて全体を収める）
	AppliedLocalSize = InLocalSize;
	AppliedScale = FMath::Max(FMath::Min(
		InLocalSize.X / FMath::Max(DesignSize.X, 1.0f),
		InLocalSize.Y / FMath::Max(DesignSize.Y, 1.0f)), 0.05f);
	const float S = AppliedScale;

	// 全面へ広げるコントロール（余白はオフセットで与える）
	const auto SetFillOffsets = [](UWidget* InWidget, const FMargin& InMargin)
	{
		if (!InWidget)
		{
			return;
		}
		if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(InWidget->Slot))
		{
			Slot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
			Slot->SetAlignment(FVector2D(0.0f, 0.0f));
			Slot->SetAutoSize(false);
			Slot->SetOffsets(InMargin);
		}
	};

	// --- 背景と舞台 ---
	const float PanelMarginPx = PanelMargin * S;
	SetFillOffsets(BackgroundBorder, FMargin(PanelMarginPx, PanelMarginPx, PanelMarginPx, PanelMarginPx));
	BackgroundBorder->SetBrush(MakeRoundedBrush(PanelCornerRadius * S, PanelBackgroundColor, PanelOutlineColor, 2.0f * S));
	SetFillOffsets(StageAreaBorder, StageAreaMargin * S);
	StageAreaBorder->SetBrush(MakeRoundedBrush(StageAreaCornerRadius * S, StageAreaColor, FLinearColor::Transparent, 0.0f));

	const FVector2D Center = StageCenter * S;
	const float CircleSide = StageCircleRadius * S * 2.0f;
	PlaceAtCenter(StageCircleBorder, Center, FVector2D(CircleSide, CircleSide), 2);
	StageCircleBorder->SetBrush(MakeRoundedBrush(StageCircleRadius * S, StageCircleColor, FLinearColor::Transparent, 0.0f));

	// --- ペダル機体（リール段だけ出す。機体を左・回転計を右へ並べる。原図比率へ等倍で収めて中央合わせ） ---
	const FVector2D MachineCenterPx = MachineCenter * S;
	const FVector2D MachineSizePx = MachineDisplaySize * S;
	PlaceAtCenter(PedalTrainer, MachineCenterPx, MachineSizePx, 3);

	// --- 回転計とその面部（機体を左へ置くため舞台中央から横＋縦のずれで右寄りへ置く。プロンプトカードとの重なりは GaugeBoxSize で管理する） ---
	const FVector2D GaugeCenter = Center + FVector2D(GaugeHorizontalOffset * S, GaugeVerticalOffset * S);
	const float FaceSide = GaugeFaceRadius * S * 2.0f;
	PlaceAtCenter(GaugeFaceBorder, GaugeCenter, FVector2D(FaceSide, FaceSide), 4);
	GaugeFaceBorder->SetBrush(MakeRoundedBrush(GaugeFaceRadius * S, GaugeFaceColor, GaugeFaceOutlineColor, 3.0f * S));
	// 針の軸は方盒内の GaugeCenterRatio の位置にある。面部の円の物理中心へ軸を合わせるため、
	// ずれぶんだけ方盒の中心を逆補正して置く（実効値は適用済みの回転計自身から読む。スタイル無効時はクラス既定が使われる）
	const FVector2D EffectiveGaugeCenterRatio = RpmGauge ? RpmGauge->GaugeCenterRatio : GaugeCenterRatio;
	const FVector2D GaugeBoxSide(GaugeBoxSize * S, GaugeBoxSize * S);
	const FVector2D GaugePivotOffset = (EffectiveGaugeCenterRatio - FVector2D(0.5f, 0.5f)) * GaugeBoxSide;
	PlaceAtCenter(RpmGauge, GaugeCenter - GaugePivotOffset, GaugeBoxSide, 7);

	// --- 連続達成ドット ---
	const float StreakSide = StreakDotRadius * S * 2.0f;
	const FVector2D StreakCenter = GaugeCenter + StreakDotOffset * S;
	PlaceAtCenter(StreakDotA, StreakCenter + FVector2D(-StreakDotSpacing * 0.5f * S, 0.0f), FVector2D(StreakSide, StreakSide), 8);
	PlaceAtCenter(StreakDotB, StreakCenter + FVector2D(StreakDotSpacing * 0.5f * S, 0.0f), FVector2D(StreakSide, StreakSide), 8);

	// --- 方向矢印バッジ（円）と自前描画の矢印（矢印は徽章と同じ中心に置いて、徽章の円の内側へ収める） ---
	const float BadgeSide = ArrowBadgeRadius * S * 2.0f;
	PlaceAtCenter(ArrowBadge, Center + ArrowBadgeOffset * S, FVector2D(BadgeSide, BadgeSide), 9);
	ArrowBadge->SetBrush(MakeRoundedBrush(ArrowBadgeRadius * S, ArrowBadgeColor, ArrowBadgeOutlineColor, 2.0f * S));
	if (ArrowGlyph)
	{
		const float GlyphSide = ArrowGlyphBox * S;
		PlaceAtCenter(ArrowGlyph, Center + ArrowBadgeOffset * S, FVector2D(GlyphSide, GlyphSide), 10);
		ArrowGlyph->SetStyle(ArrowColor, ArrowCornerRoundness);
	}

	// --- 目標線（線の中心は ApplyArmLayout で腕の先端へ合わせる。ここは太さと角だけ） ---
	TargetLineImage->SetBrush(MakeRoundedBrush(TargetLineThickness * S * 0.5f, FLinearColor::White, FLinearColor::Transparent, 0.0f));

	// --- 文字（寸法は文字に合わせる） ---
	PlaceAtCenter(TitleText, TitlePosition * S, FVector2D::ZeroVector, 10);
	PlaceAtCenter(GaugeLabelText, GaugeCenter + GaugeLabelOffset * S, FVector2D::ZeroVector, 9);

	// --- モードバッジ（右肩の丸角ラベル。非表示中も現在モードの地色で描き直し、表示状態も復元する） ---
	PlaceAtCenter(ModeBadgeBorder, ModeBadgePosition * S, ModeBadgeSize * S, 11);
	if (ModeBadgeBorder)
	{
		ModeBadgeBorder->SetBrush(MakeRoundedBrush(ModeBadgeCornerRadius * S, ResolveModeBadgeBackgroundColor(), FLinearColor::Transparent, 0.0f));
		SetDynamicVisible(ModeBadgeBorder, bModeBadgeVisible);
	}

	// --- プロンプトカード（器は影ぶんだけ高い。影と本体の余白も倍率に合わせ直す） ---
	const FVector2D CardBoxSize = FVector2D(PromptCardSize.X * S, (PromptCardSize.Y + PromptCardShadowOffset) * S);
	const FVector2D CardBoxCenter = PromptCardCenter * S + FVector2D(0.0f, PromptCardShadowOffset * 0.5f * S);
	PlaceAtCenter(PromptCardRoot, CardBoxCenter, CardBoxSize, 12);
	if (USizeBox* CardBox = Cast<USizeBox>(PromptCardRoot))
	{
		CardBox->SetWidthOverride(CardBoxSize.X);
		CardBox->SetHeightOverride(CardBoxSize.Y);
	}
	if (UOverlaySlot* ShadowSlot = Cast<UOverlaySlot>(PromptCardShadow->Slot))
	{
		ShadowSlot->SetPadding(FMargin(0.0f, PromptCardShadowOffset * S, 0.0f, 0.0f));
	}
	if (UOverlaySlot* CardSlot = Cast<UOverlaySlot>(PromptCard->Slot))
	{
		CardSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, PromptCardShadowOffset * S));
	}
	PromptCardShadow->SetBrush(MakeRoundedBrush(PromptCardCornerRadius * S, PromptCardShadowColor, FLinearColor::Transparent, 0.0f));
	PromptCard->SetBrush(MakeRoundedBrush(PromptCardCornerRadius * S, PromptCardColor, PromptCardOutlineColor, 2.0f * S));
	PromptCard->SetPadding(PromptCardPadding * S);

	// --- 腕の軌道弧と腕（親と同じ座標系を使うため全面へ広げる） ---
	SetFillOffsets(GuideTrack, FMargin(0.0f));
	SetFillOffsets(ArmGuide, FMargin(0.0f));
	if (GuideTrack)
	{
		GuideTrack->SetStyle(TrackColor, TrackThickness * S);
	}
	ApplyArmLayout();

	// 倍率が変わったときだけフォントを作り直す
	if (!FMath::IsNearlyEqual(FontAppliedScale, S, 0.01f))
	{
		ApplyTextStyles();
	}
}

void UFishingTutorialPanelWidget::ApplyArmLayout()
{
	const float S = AppliedScale;

	if (ArmGuide)
	{
		FArmGuideEmbeddedLayout Embedded;
		Embedded.ArmDisplayHeight = ArmDisplayHeight * S;
		Embedded.ArmPivotPosition = ArmPivot * S;
		ArmGuide->ApplyEmbeddedLayout(Embedded);
	}

	// マーカーは腕の先端（手高 0%／100%）へ置く
	const float MarkerSide = MarkerDotRadius * S * 2.0f;
	FVector2D TipPosition = FVector2D::ZeroVector;
	if (ArmGuide && ArmGuide->ComputeArmTipLocalPosition(0.0f, TipPosition))
	{
		PlaceAtCenter(MarkerLowerImage, TipPosition, FVector2D(MarkerSide, MarkerSide), 8);
	}
	if (ArmGuide && ArmGuide->ComputeArmTipLocalPosition(1.0f, TipPosition))
	{
		PlaceAtCenter(MarkerUpperImage, TipPosition, FVector2D(MarkerSide, MarkerSide), 8);
	}

	// 軌道弧はマーカーに被らないよう両端を少し手前に詰める（手高 0% 側の角度の方が大きい）
	if (GuideTrack && ArmGuide)
	{
		FVector2D Pivot = FVector2D::ZeroVector;
		float Radius = 0.0f;
		float StartAngleDeg = 0.0f;
		float EndAngleDeg = 0.0f;
		if (ArmGuide->GetArmSweep(Pivot, Radius, StartAngleDeg, EndAngleDeg) && Radius > 1.0f)
		{
			const float InsetDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp((MarkerDotRadius * S * 1.8f) / Radius, 0.0f, 0.9f)));
			GuideTrack->SetArc(Pivot, Radius, StartAngleDeg - InsetDeg, EndAngleDeg + InsetDeg);
		}
		else
		{
			GuideTrack->SetArc(Pivot, 0.0f, 0.0f, 0.0f);
		}
	}

	// 目標線は表示中のときだけ先端位置へ合わせ直す
	SetTargetLine(bTargetLineVisible, TargetLinePercent);
}

void UFishingTutorialPanelWidget::ApplyTextStyles()
{
	if (!TitleText || bDesignerLayout)
	{
		// Designer 結び付け：フォントはデザイナーのものをそのまま使う（触らない）
		return;
	}

	SetupTextStyle(TitleText, TitleFontSize, TitleColor);
	SetupTextStyle(GaugeLabelText, GaugeLabelFontSize, GaugeLabelColor);
	SetupTextStyle(ModeBadgeText, ModeBadgeFontSize, ResolveModeBadgeTextColor());
	SetupTextStyle(PromptSubtitleText, PromptSubtitleFontSize, PromptSubtitleColor);
	// 見出しの色はトーンで決まるため、フォントを作り直したときに現在のトーンへ戻す
	SetupTextStyle(PromptHeadlineText, PromptHeadlineFontSize, ResolveToneColor(PromptTone));
	FontAppliedScale = AppliedScale;
}

void UFishingTutorialPanelWidget::ApplyGaugeStyle()
{
	if (!RpmGauge || !bApplyGaugeStyle)
	{
		return;
	}

	// 正式 HUD 用の細い線・小さな文字の既定値を、拡大して見せる分だけ太く・大きくする
	RpmGauge->GaugeRadiusRatio = GaugeRadiusRatio;
	RpmGauge->GaugeCenterRatio = GaugeCenterRatio;
	RpmGauge->ScaleLabelFontSize = GaugeScaleLabelFontSize;
	RpmGauge->MajorTickThickness = GaugeMajorTickThickness;
	RpmGauge->NeedleThickness = GaugeNeedleThickness;
	RpmGauge->ZoneBandRatio = GaugeZoneBandRatio;
	RpmGauge->TooSlowZoneColor = GaugeTooSlowZoneColor;
	RpmGauge->SafeZoneColor = GaugeSafeZoneColor;
	RpmGauge->DangerZoneColor = GaugeDangerZoneColor;
	RpmGauge->TickColor = GaugeTickColor;
	RpmGauge->ScaleLabelColor = GaugeScaleLabelColor;
	RpmGauge->NeedleColor = GaugeNeedleColor;
	RpmGauge->StateGoodColor = GaugeNeedleGoodColor;
	RpmGauge->StateTooSlowColor = GaugeNeedleTooSlowColor;
	RpmGauge->StateTooFastColor = GaugeNeedleTooFastColor;
}

void UFishingTutorialPanelWidget::PlaceAtCenter(UWidget* InWidget, const FVector2D& InCenter, const FVector2D& InSize, int32 InZOrder) const
{
	if (!InWidget)
	{
		return;
	}

	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(InWidget->Slot))
	{
		CanvasSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CanvasSlot->SetPosition(InCenter);
		CanvasSlot->SetSize(InSize);
		// 寸法ゼロは「文字に合わせる」の合図
		CanvasSlot->SetAutoSize(InSize.IsNearlyZero());
		CanvasSlot->SetZOrder(InZOrder);
	}
}

void UFishingTutorialPanelWidget::SetDynamicVisible(UWidget* InWidget, bool bInVisible)
{
	if (!InWidget)
	{
		return;
	}

	// Designer 結び付けの通常コントロールは、デザイナーが選んだ可視性（Visible／SelfHitTestInvisible など）へ戻す。
	// 覚えていない部品（動的部品・散開円点）はネイティブ回帰と同じ切替
	const TWeakObjectPtr<UWidget> Key(InWidget);
	if (const ESlateVisibility* Original = DesignerOriginalVisibility.Find(Key))
	{
		const ESlateVisibility Restored = bInVisible ? *Original : ESlateVisibility::Collapsed;
		if (InWidget->GetVisibility() != Restored)
		{
			InWidget->SetVisibility(Restored);
		}
		return;
	}

	const ESlateVisibility NewVisibility = bInVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (InWidget->GetVisibility() != NewVisibility)
	{
		InWidget->SetVisibility(NewVisibility);
	}
}

// ==================== Designer 結び付け ====================

bool UFishingTutorialPanelWidget::IsEditorPreviewContext() const
{
	// WBP デザイナーの預覧はワールドを持たず、レベルビューポートの預覧はエディタワールド。ゲーム中は必ずゲームワールド
	const UWorld* World = GetWorld();
	return !World || !World->IsGameWorld();
}

bool UFishingTutorialPanelWidget::IsDesignerOwnedSparkDots() const
{
	return bDesignerLayout && (Image_SparkDot1 || Image_SparkDot2 || Image_SparkDot3);
}

void UFishingTutorialPanelWidget::AddDynamicFillChild(UCanvasPanel* InCanvas, UWidget* InChild, int32 InZOrder)
{
	if (!InCanvas || !InChild || InChild->GetParent())
	{
		return;
	}

	if (UCanvasPanelSlot* Slot = InCanvas->AddChildToCanvas(InChild))
	{
		Slot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		Slot->SetAlignment(FVector2D(0.0f, 0.0f));
		Slot->SetAutoSize(false);
		Slot->SetOffsets(FMargin(0.0f));
		Slot->SetZOrder(InZOrder);
	}
}

void UFishingTutorialPanelWidget::FillOverlaySlot(UWidget* InChild)
{
	// OverlaySlot は既定で Left／Top のため、子を持たない自前描画 Widget が零寸法になる。全面へ広げる
	//（Border／SizeBox など他の Slot は既定で全面に広げるため触らない）
	if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(InChild ? InChild->Slot : nullptr))
	{
		OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
		OverlaySlot->SetVerticalAlignment(VAlign_Fill);
		OverlaySlot->SetPadding(FMargin(0.0f));
	}
}

bool UFishingTutorialPanelWidget::AreDesignerComponentsAttached() const
{
	const UWidgetTree* Tree = WidgetTree;
	if (!Tree || !Tree->RootWidget)
	{
		return false;
	}

	// 動的部品が今の木のルートから親の連鎖で辿れるか（デザイナーが木を差し替えたら辿れない）。
	// 省かれた部品（null）は確認対象から外す
	const UWidget* Root = Tree->RootWidget;
	const auto ReachesRoot = [Root](const UWidget* InWidget) -> bool
	{
		const UWidget* Node = InWidget;
		int32 Guard = 0;
		while (Node && Guard++ < 64)
		{
			if (Node == Root)
			{
				return true;
			}
			Node = Node->GetParent();
		}
		return false;
	};
	const auto Ok = [&ReachesRoot](const UWidget* InWidget) -> bool
	{
		return !InWidget || ReachesRoot(InWidget);
	};

	return Ok(GuideTrack) && Ok(ArmGuide) && Ok(TargetLineImage) && Ok(MarkerLowerImage) && Ok(MarkerUpperImage)
		&& Ok(ArrowBadge) && Ok(ArrowGlyph) && Ok(GaugeFaceBorder) && Ok(RpmGauge) && Ok(PedalTrainer);
}

void UFishingTutorialPanelWidget::EnsureDesignerComponents()
{
	UWidgetTree* Tree = WidgetTree;
	if (!Tree || !Tree->RootWidget)
	{
		return;
	}

	// 前回生成した動的部品が木から外れていたら（デザイナーの再構築で木が差し替わった）参照を捨てて作り直す
	if (bDesignerComponentsCreated && AreDesignerComponentsAttached())
	{
		return;
	}

	bDesignerLayout = true;
	bDesignerComponentsCreated = true;
	DesignerOriginalVisibility.Empty();

	// 通常コントロールの可視状態を覚える（表示時にデザイナーが選んだ可視性へ戻すため）。
	// 散開円点は常に C++ が出し入れするため覚えない
	UWidget* RegularControls[] = { Text_StageTitle.Get(), Panel_ArmStage.Get(), Panel_GaugeStage.Get(), Text_GaugeLabel.Get(),
		Border_ModeBadge.Get(), Panel_PromptCard.Get(), Image_StreakDotA.Get(), Image_StreakDotB.Get() };
	for (UWidget* Regular : RegularControls)
	{
		if (Regular)
		{
			DesignerOriginalVisibility.Add(TWeakObjectPtr<UWidget>(Regular), Regular->GetVisibility());
		}
	}

	// 通常コントロールの結び付け（無い部品は null のまま＝その表示だけ出せない）
	TitleText = Text_StageTitle;
	GaugeLabelText = Text_GaugeLabel;
	ModeBadgeBorder = Border_ModeBadge;
	ModeBadgeText = Text_ModeBadge;
	PromptCardRoot = Panel_PromptCard;
	PromptHeadlineText = Text_PromptHeadline;
	PromptSubtitleText = Text_PromptSubtitle;
	StreakDotA = Image_StreakDotA;
	StreakDotB = Image_StreakDotB;
	SparkDot1 = Image_SparkDot1;
	SparkDot2 = Image_SparkDot2;
	SparkDot3 = Image_SparkDot3;

	// 前回分の動的部品を捨てる
	ArmGuide = nullptr;
	GuideTrack = nullptr;
	TargetLineImage = nullptr;
	MarkerLowerImage = nullptr;
	MarkerUpperImage = nullptr;
	ArrowBadge = nullptr;
	ArrowGlyph = nullptr;
	GaugeFaceBorder = nullptr;
	RpmGauge = nullptr;
	PedalTrainer = nullptr;

	// 動的部品の行き先（名前付きキャンバス → 無ければルートキャンバス → それも無ければ省く）
	RootCanvas = Cast<UCanvasPanel>(Tree->RootWidget);
	UCanvasPanel* ArmCanvas = Panel_ArmSpace ? Panel_ArmSpace : RootCanvas;
	UCanvasPanel* GaugeCanvas = Panel_GaugeSpace ? Panel_GaugeSpace : RootCanvas;

	auto Make = [Tree](UClass* InClass, const TCHAR* InName) -> UWidget*
	{
		return Tree->ConstructWidget<UWidget>(InClass, FName(InName));
	};

	// --- 腕ガイド・軌道弧・目標線・端マーカー・方向矢印バッジ（腕スペース。Z順はネイティブ回帰と同じ） ---
	if (ArmCanvas)
	{
		if (ArmGuideClass)
		{
			ArmGuide = CreateWidget<UArmGuideWidget>(this, ArmGuideClass);
			AddDynamicFillChild(ArmCanvas, ArmGuide, 6);
		}

		GuideTrack = CreateWidget<UTutorialGuideTrackWidget>(this);
		AddDynamicFillChild(ArmCanvas, GuideTrack, 3);
		if (GuideTrack)
		{
			GuideTrack->SetStyle(TrackColor, TrackThickness);
			GuideTrack->SetVisibility(ESlateVisibility::Collapsed);
		}

		TargetLineImage = Cast<UImage>(Make(UImage::StaticClass(), TEXT("DynTargetLine")));
		AddDynamicFillChild(ArmCanvas, TargetLineImage, 5);
		if (TargetLineImage)
		{
			TargetLineImage->SetBrush(MakeRoundedBrush(TargetLineThickness * 0.5f, FLinearColor::White, FLinearColor::Transparent, 0.0f));
			TargetLineImage->SetColorAndOpacity(TargetLineColor);
			TargetLineImage->SetVisibility(ESlateVisibility::Collapsed);
		}

		MarkerLowerImage = Cast<UImage>(Make(UImage::StaticClass(), TEXT("DynMarkerLower")));
		MarkerUpperImage = Cast<UImage>(Make(UImage::StaticClass(), TEXT("DynMarkerUpper")));
		AddDynamicFillChild(ArmCanvas, MarkerLowerImage, 8);
		AddDynamicFillChild(ArmCanvas, MarkerUpperImage, 8);
		for (UImage* Marker : { MarkerLowerImage.Get(), MarkerUpperImage.Get() })
		{
			if (Marker)
			{
				Marker->SetBrush(MakeCircleBrush(MarkerOutlineColor, 2.0f));
				Marker->SetColorAndOpacity(MarkerColor);
				Marker->SetVisibility(ESlateVisibility::Collapsed);
			}
		}

		ArrowBadge = Cast<UBorder>(Make(UBorder::StaticClass(), TEXT("DynArrowBadge")));
		AddDynamicFillChild(ArmCanvas, ArrowBadge, 9);
		if (ArrowBadge)
		{
			ArrowBadge->SetVisibility(ESlateVisibility::Collapsed);
		}

		ArrowGlyph = CreateWidget<UTutorialArrowGlyphWidget>(this);
		AddDynamicFillChild(ArmCanvas, ArrowGlyph, 10);
		if (ArrowGlyph)
		{
			ArrowGlyph->SetStyle(ArrowColor, ArrowCornerRoundness);
			ArrowGlyph->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	else if (!bDesignerArmSpaceWarningLogged)
	{
		bDesignerArmSpaceWarningLogged = true;
		UE_LOG(LogFishing, Warning, TEXT("[TutorialPanel] Panel_ArmSpace もルート CanvasPanel も無いため、腕の動的部品（腕ガイド・軌道弧・目標線・端マーカー・方向矢印）を描画できません: %s"), *GetPathNameSafe(this));
	}

	// --- 回転計の面部と回転計（回転計スペース） ---
	if (GaugeCanvas)
	{
		GaugeFaceBorder = Cast<UBorder>(Make(UBorder::StaticClass(), TEXT("DynGaugeFace")));
		AddDynamicFillChild(GaugeCanvas, GaugeFaceBorder, 4);
		if (GaugeFaceBorder)
		{
			GaugeFaceBorder->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (RpmGaugeClass)
	{
		// 実行時は所有 Player から生成する（回転計が正式 Pawn を見えるようにする）。エディタでは親 Widget から
		const TSubclassOf<UUserWidget> GaugeClass = RpmGaugeClass;
		APlayerController* OwningPlayer = GetOwningPlayer();
		RpmGauge = OwningPlayer ? CreateWidget<URpmGaugeWidget>(OwningPlayer, GaugeClass) : CreateWidget<URpmGaugeWidget>(this, GaugeClass);
		if (RpmGauge)
		{
			if (GaugeCanvas)
			{
				AddDynamicFillChild(GaugeCanvas, RpmGauge, 7);
			}
			else if (Panel_PedalSpace)
			{
				Panel_PedalSpace->AddChild(RpmGauge);
				FillOverlaySlot(RpmGauge);
			}
			ApplyGaugeStyle();
			RpmGauge->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			UE_LOG(LogFishing, Warning, TEXT("[TutorialPanel] 回転計 Widget の生成に失敗しました（回転計なしで動作します）"));
		}
	}

	// --- ペダル機体（Panel_PedalSpace が有ればそこへ全面で。無ければ回転計スペースがルートキャンバスのとき設計 px 位置へ） ---
	if (PedalTrainerClass)
	{
		PedalTrainer = CreateWidget<UTutorialPedalTrainerWidget>(this, PedalTrainerClass);
		if (PedalTrainer)
		{
			if (Panel_PedalSpace)
			{
				if (UCanvasPanel* PedalCanvas = Cast<UCanvasPanel>(Panel_PedalSpace))
				{
					AddDynamicFillChild(PedalCanvas, PedalTrainer, 3);
				}
				else
				{
					Panel_PedalSpace->AddChild(PedalTrainer);
					FillOverlaySlot(PedalTrainer);
				}
			}
			else if (GaugeCanvas)
			{
				AddDynamicFillChild(GaugeCanvas, PedalTrainer, 3);
			}
			else
			{
				PedalTrainer = nullptr;
			}
			if (PedalTrainer)
			{
				PedalTrainer->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	// 暫定配置（実寸が取れる前は DesignSize と同じ倍率で置く。全面のままで大きな円として見えないようにする）
	if (AppliedLocalSize.IsNearlyZero())
	{
		AppliedLocalSize = DesignSize;
	}
	LastDesignerArmSpaceSize = FVector2D::ZeroVector;
	LastDesignerGaugeSpaceSize = FVector2D::ZeroVector;
	UpdateDesignerDynamicLayout();
}

void UFishingTutorialPanelWidget::UpdateDesignerDynamicLayout()
{
	if (!bDesignerLayout)
	{
		return;
	}

	UCanvasPanel* ArmCanvas = Panel_ArmSpace ? Panel_ArmSpace : RootCanvas;
	UCanvasPanel* GaugeCanvas = Panel_GaugeSpace ? Panel_GaugeSpace : RootCanvas;

	// 腕スペースの実寸 → DesignSize からの等倍率（未計測の間は描画寸法で代用）
	FVector2D ArmSize = ArmCanvas ? ArmCanvas->GetCachedGeometry().GetLocalSize() : FVector2D::ZeroVector;
	FVector2D GaugeSize = GaugeCanvas ? GaugeCanvas->GetCachedGeometry().GetLocalSize() : FVector2D::ZeroVector;
	if (ArmSize.X <= 1.0f || ArmSize.Y <= 1.0f)
	{
		ArmSize = AppliedLocalSize;
	}
	if (ArmSize.X <= 1.0f || ArmSize.Y <= 1.0f)
	{
		return;
	}
	if (GaugeSize.X <= 1.0f || GaugeSize.Y <= 1.0f)
	{
		GaugeSize = ArmSize;
	}

	const float S = FMath::Max(FMath::Min(
		ArmSize.X / FMath::Max(DesignSize.X, 1.0f),
		ArmSize.Y / FMath::Max(DesignSize.Y, 1.0f)), 0.05f);
	AppliedScale = S;

	// 実寸が変わっていないなら何もしない（毎フレーム呼ばれる前提）
	if (ArmSize.Equals(LastDesignerArmSpaceSize, 0.5f) && GaugeSize.Equals(LastDesignerGaugeSpaceSize, 0.5f))
	{
		return;
	}
	LastDesignerArmSpaceSize = ArmSize;
	LastDesignerGaugeSpaceSize = GaugeSize;

	// --- 腕（腕ガイドの埋め込みレイアウト・端マーカー・軌道弧・目標線） ---
	if (GuideTrack)
	{
		GuideTrack->SetStyle(TrackColor, TrackThickness * S);
	}
	ApplyArmLayout();

	// --- 方向矢印バッジ（円）と自前描画の矢印（舞台中央からのずれを設計 px で指定） ---
	const FVector2D BadgeCenter = StageCenter * S + ArrowBadgeOffset * S;
	const float BadgeSide = ArrowBadgeRadius * S * 2.0f;
	PlaceAtCenter(ArrowBadge, BadgeCenter, FVector2D(BadgeSide, BadgeSide), 9);
	if (ArrowBadge)
	{
		ArrowBadge->SetBrush(MakeRoundedBrush(ArrowBadgeRadius * S, ArrowBadgeColor, ArrowBadgeOutlineColor, 2.0f * S));
	}
	const float GlyphSide = ArrowGlyphBox * S;
	PlaceAtCenter(ArrowGlyph, BadgeCenter, FVector2D(GlyphSide, GlyphSide), 10);
	if (ArrowGlyph)
	{
		ArrowGlyph->SetStyle(ArrowColor, ArrowCornerRoundness);
	}

	// --- 回転計グループ（正方形スペース＝GaugeBoxSize 相当。針の軸＝GaugeCenterRatio の位置へ面部の中心を合わせる） ---
	if (GaugeCanvas)
	{
		const FVector2D EffectiveGaugeCenterRatio = RpmGauge ? RpmGauge->GaugeCenterRatio : GaugeCenterRatio;
		const float GaugeS = FMath::Min(GaugeSize.X, GaugeSize.Y) / FMath::Max(GaugeBoxSize, 1.0f);
		const FVector2D FaceCenter = GaugeSize * 0.5f + (EffectiveGaugeCenterRatio - FVector2D(0.5f, 0.5f)) * GaugeSize;
		const float FaceRadius = GaugeFaceRadius * GaugeS;
		PlaceAtCenter(GaugeFaceBorder, FaceCenter, FVector2D(FaceRadius * 2.0f, FaceRadius * 2.0f), 4);
		if (GaugeFaceBorder)
		{
			GaugeFaceBorder->SetBrush(MakeRoundedBrush(FaceRadius, GaugeFaceColor, GaugeFaceOutlineColor, 3.0f * GaugeS));
		}
		PlaceAtCenter(RpmGauge, GaugeSize * 0.5f, GaugeSize, 7);
	}

	// --- ペダル機体（Panel_PedalSpace が無く、ルートキャンバスへ置いたときだけ設計 px の機体位置へ。全面のホストに載せた場合は触らない） ---
	if (PedalTrainer && !Panel_PedalSpace && GaugeCanvas && GaugeCanvas == RootCanvas.Get())
	{
		PlaceAtCenter(PedalTrainer, MachineCenter * S, MachineDisplaySize * S, 3);
	}
}

#if WITH_EDITOR
void UFishingTutorialPanelWidget::StartDesignTimeTicker()
{
	if (DesignTickerHandle.IsValid() || !IsEditorPreviewContext())
	{
		return;
	}
	DesignTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UFishingTutorialPanelWidget::TickDesignTimeLayout));
}

bool UFishingTutorialPanelWidget::TickDesignTimeLayout(float InDeltaTime)
{
	// ゲームワールドになったら登録を解除する（弱参照バインドのため破棄後は自動で外れる）
	if (!IsEditorPreviewContext())
	{
		DesignTickerHandle.Reset();
		return false;
	}

	if (bDesignerLayout)
	{
		// レベルビューポートでは Designing フラグが PreConstruct の後に立つため、ここで預覧サンプルを出す
		if (IsDesignTime() && PreviewMode != LastAppliedPreview)
		{
			ApplyPreviewSample(PreviewMode);
		}
		UpdateDesignerDynamicLayout();

		// 回転計を表示中のとき、デザイナーでは動かない回転計側の Tick の代わりに描画キャッシュ（目盛り・弧・針）を作らせる。
		// 寸法は配置済みの CachedGeometry から読み、確定する前（1px 以下）は渡さない
		if (RpmGauge && bGaugeStageShown && RpmGauge->GetVisibility() != ESlateVisibility::Collapsed)
		{
			const FVector2D GaugeSize = RpmGauge->GetCachedGeometry().GetLocalSize();
			if (GaugeSize.X > 1.0 && GaugeSize.Y > 1.0)
			{
				RpmGauge->UpdatePreviewDrawCache(GaugeSize);
			}
		}

		// ペダル機体も同じく GameMode の Tick が無いため、ここで純表示の回転だけ進める（見本の入力値は ApplyPreviewSample 済み）
		if (PedalTrainer && bGaugeStageShown && PedalTrainer->GetVisibility() != ESlateVisibility::Collapsed)
		{
			PedalTrainer->AdvanceAnimation(InDeltaTime);
		}
	}
	return true;
}
#endif

void UFishingTutorialPanelWidget::SetupTextStyle(UTextBlock* InText, float InFontSize, const FLinearColor& InColor) const
{
	if (!InText)
	{
		return;
	}

	// エンジン内蔵サンセリフ（Roboto）の太字。日本語はフォールバック描画のため、文字色と同色の
	// 細い縁で仮名まで太く見せる（ArmGuideWidget と同一の方針）
	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FMath::Max(FMath::RoundToInt32(InFontSize * AppliedScale), 8));
	Font.OutlineSettings.OutlineSize = 1;
	Font.OutlineSettings.OutlineColor = FLinearColor(InColor);
	InText->SetFont(Font);
	InText->SetColorAndOpacity(FSlateColor(InColor));
	InText->SetJustification(ETextJustify::Center);
	InText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

FLinearColor UFishingTutorialPanelWidget::ResolveToneColor(ETutorialPromptTone InTone) const
{
	switch (InTone)
	{
	case ETutorialPromptTone::Practice:	return PromptTonePracticeColor;
	case ETutorialPromptTone::Good:		return PromptToneGoodColor;
	case ETutorialPromptTone::Nudge:		return PromptToneNudgeColor;
	case ETutorialPromptTone::Warn:		return PromptToneWarnColor;
	case ETutorialPromptTone::Device:		return PromptToneDeviceColor;
	case ETutorialPromptTone::Neutral:
	default:								return PromptToneNeutralColor;
	}
}

FLinearColor UFishingTutorialPanelWidget::ResolveModeBadgeBackgroundColor() const
{
	return bModeBadgeDemo ? DemoModeBadgeBackgroundColor : PracticeModeBadgeBackgroundColor;
}

FLinearColor UFishingTutorialPanelWidget::ResolveModeBadgeTextColor() const
{
	return bModeBadgeDemo ? DemoModeBadgeTextColor : PracticeModeBadgeTextColor;
}

// ==================== 表示 I/F ====================

void UFishingTutorialPanelWidget::AdvanceAnimation(float InDeltaTime)
{
	// ペダル機体の回転はカードの有無に関係なく毎フレーム進める（GameMode の Tick から呼ばれる前提）
	if (PedalTrainer)
	{
		PedalTrainer->AdvanceAnimation(InDeltaTime);
	}

	if (!PromptCardRoot)
	{
		return;
	}

	const float DeltaSeconds = FMath::Max(InDeltaTime, 0.0f);
	const float S = AppliedScale;

	// --- カードの出現アニメ（下から上へ・淡入・一度だけ跳ねる拡縮） ---
	PromptAge += DeltaSeconds;
	const float TotalSeconds = FMath::Max(PromptPopSeconds + PromptSettleSeconds, 0.01f);
	if (bPromptCardVisible && PromptAge < TotalSeconds)
	{
		float ScaleValue = 1.0f;
		if (PromptAge < PromptPopSeconds)
		{
			// 前半: 開始倍率から頂点まで拡げる
			ScaleValue = FMath::Lerp(PromptStartScale, PromptPeakScale, SmoothEase(PromptAge / FMath::Max(PromptPopSeconds, 0.01f)));
		}
		else
		{
			// 後半: 頂点から等倍へ戻す
			ScaleValue = FMath::Lerp(PromptPeakScale, 1.0f, SmoothEase((PromptAge - PromptPopSeconds) / FMath::Max(PromptSettleSeconds, 0.01f)));
		}
		const float AlphaValue = SmoothEase(PromptAge / FMath::Max(PromptFadeSeconds, 0.01f));
		const float RiseValue = PromptRisePixels * S * (1.0f - SmoothEase(PromptAge / TotalSeconds));

		PromptCardRoot->SetRenderOpacity(AlphaValue);
		PromptCardRoot->SetRenderScale(FVector2D(ScaleValue, ScaleValue));
		PromptCardRoot->SetRenderTranslation(FVector2D(0.0f, RiseValue));
		bPromptTransformDirty = true;
	}
	else if (bPromptTransformDirty)
	{
		// アニメが終わったら等倍・不透明・元位置へ戻す（以後は毎フレーム触らない）
		PromptCardRoot->SetRenderOpacity(1.0f);
		PromptCardRoot->SetRenderScale(FVector2D(1.0f, 1.0f));
		PromptCardRoot->SetRenderTranslation(FVector2D(0.0f, 0.0f));
		bPromptTransformDirty = false;
	}

	// --- 円点の散開（外側へ動き、真ん中で最も明るく両端で消える） ---
	if (DotBurstAge < 0.0f || DotBurstSeconds <= 0.0f)
	{
		return;
	}

	DotBurstAge += DeltaSeconds;
	const float BurstT = FMath::Clamp(DotBurstAge / DotBurstSeconds, 0.0f, 1.0f);
	const float Travel = SmoothEase(BurstT);
	const float BurstAlpha = FMath::Sin(PI * BurstT);

	// 始点はカードの左右の上端。向きは外側へ少し上へ
	const FVector2D CardCenter = PromptCardCenter * S;
	const float HalfWidth = PromptCardSize.X * 0.5f * S;
	const FVector2D Bases[3] = {
		FVector2D(-HalfWidth - 16.0f * S, -36.0f * S),
		FVector2D( HalfWidth + 16.0f * S, -40.0f * S),
		FVector2D( HalfWidth + 28.0f * S, -20.0f * S) };
	const FVector2D Directions[3] = {
		FVector2D(-15.0f, -10.0f),
		FVector2D( 17.0f, -12.0f),
		FVector2D( 11.0f,  -3.0f) };
	UImage* Sparks[3] = { SparkDot1, SparkDot2, SparkDot3 };

	const float SparkSide = SparkDotRadius * S * 2.0f;
	const FLinearColor SparkTint(SparkDotColor.R, SparkDotColor.G, SparkDotColor.B, SparkDotColor.A * BurstAlpha);
	const bool bDesignerSparks = IsDesignerOwnedSparkDots();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UImage* Spark = Sparks[Index];
		if (!Spark)
		{
			continue;
		}
		const FVector2D TravelOffset = Directions[Index].GetSafeNormal() * (DotBurstDistance * S) * Travel;
		if (bDesignerSparks)
		{
			// Designer 配置の円点：Slot（基準位置）は触らず、描画上の平行移動だけで散かす
			Spark->SetRenderTranslation(TravelOffset);
		}
		else
		{
			const FVector2D Offset = Bases[Index] + TravelOffset;
			PlaceAtCenter(Spark, CardCenter + Offset, FVector2D(SparkSide, SparkSide), 13);
		}
		Spark->SetColorAndOpacity(SparkTint);
		if (BurstT >= 1.0f)
		{
			Spark->SetVisibility(ESlateVisibility::Collapsed);
			if (bDesignerSparks)
			{
				Spark->SetRenderTranslation(FVector2D::ZeroVector);
			}
		}
	}
	if (BurstT >= 1.0f)
	{
		DotBurstAge = -1.0f;
	}
}

void UFishingTutorialPanelWidget::SetStageTitle(const FText& InText)
{
	if (!TitleText)
	{
		return;
	}

	if (!TitleText->GetText().EqualTo(InText))
	{
		TitleText->SetText(InText);
	}
	SetDynamicVisible(TitleText, !InText.IsEmpty());
}

void UFishingTutorialPanelWidget::ShowArmStage(bool bInShow)
{
	bArmStageShown = bInShow;

	// 部品ごとの表示要求は残したまま、ステージごとに出し入れする（Designer の段の器があればそれごと）
	SetDynamicVisible(Panel_ArmStage, bInShow);
	SetDynamicVisible(GuideTrack, bInShow && bEndMarkersVisible);
	SetDynamicVisible(MarkerLowerImage, bInShow && bEndMarkersVisible);
	SetDynamicVisible(MarkerUpperImage, bInShow && bEndMarkersVisible);
	SetDynamicVisible(TargetLineImage, bInShow && bTargetLineVisible);
	SetDynamicVisible(ArrowBadge, bInShow && bDirectionArrowVisible);
	SetDynamicVisible(ArrowGlyph, bInShow && bDirectionArrowVisible);

	if (!bInShow)
	{
		// 腕ガイド本体は入力の Mode で消す（次の SetArmDisplay で戻る）
		SetArmDisplay(0.0f, false, 0.0f, false);
	}
}

void UFishingTutorialPanelWidget::ShowGaugeStage(bool bInShow)
{
	bGaugeStageShown = bInShow;

	SetDynamicVisible(Panel_GaugeStage, bInShow);
	SetDynamicVisible(GaugeFaceBorder, bInShow);
	SetDynamicVisible(RpmGauge, bInShow);
	SetDynamicVisible(PedalTrainer, bInShow);
	SetDynamicVisible(StreakDotA, bInShow);
	SetDynamicVisible(StreakDotB, bInShow);
	const bool bHasLabel = GaugeLabelText && !GaugeLabelText->GetText().IsEmpty();
	SetDynamicVisible(GaugeLabelText, bInShow && bHasLabel);
}

void UFishingTutorialPanelWidget::SetArmDisplay(float InHandPercent, bool bInHandValid, float InTargetPercent, bool bInTargetValid)
{
	if (!ArmGuide)
	{
		return;
	}

	// 測定モードは「手位置・目標位置・矢印・文案を実データで指定できる」唯一のモードのためこれを使う。
	// 文案と矢印は本 Widget 側で持つため渡さない（腕ガイドの文案領域は埋め込み時に畳んである）
	FArmGuideInput Input;
	Input.Mode = bArmStageShown ? EArmGuideMode::Measurement : EArmGuideMode::Hidden;
	Input.bHandValid = bInHandValid;
	Input.HandPercent = InHandPercent;
	Input.bTargetValid = bInTargetValid;
	Input.TargetPercent = InTargetPercent;
	Input.bShowArrow = false;
	ArmGuide->ApplyGuideInput(Input);
}

void UFishingTutorialPanelWidget::SetTargetLine(bool bInVisible, float InPercent)
{
	bTargetLineVisible = bInVisible;
	TargetLinePercent = InPercent;

	if (!TargetLineImage)
	{
		return;
	}

	// 線の中心を腕の先端へ合わせる（高さは腕の角度写像から逆算するため同じ割合で常に一致する）
	FVector2D TipPosition = FVector2D::ZeroVector;
	if (bInVisible && ArmGuide && ArmGuide->ComputeArmTipLocalPosition(InPercent, TipPosition))
	{
		const float S = AppliedScale;
		PlaceAtCenter(TargetLineImage, TipPosition, FVector2D(TargetLineHalfWidth * S * 2.0f, TargetLineThickness * S), 5);
	}
	SetDynamicVisible(TargetLineImage, bInVisible && bArmStageShown);
}

void UFishingTutorialPanelWidget::SetEndMarkers(bool bInVisible)
{
	bEndMarkersVisible = bInVisible;
	SetDynamicVisible(GuideTrack, bInVisible && bArmStageShown);
	SetDynamicVisible(MarkerLowerImage, bInVisible && bArmStageShown);
	SetDynamicVisible(MarkerUpperImage, bInVisible && bArmStageShown);
}

void UFishingTutorialPanelWidget::SetDirectionArrow(bool bInShow, bool bInPointUp)
{
	bDirectionArrowVisible = bInShow;
	bDirectionArrowUp = bInPointUp;

	SetDynamicVisible(ArrowBadge, bInShow && bArmStageShown);
	SetDynamicVisible(ArrowGlyph, bInShow && bArmStageShown);
	if (ArrowGlyph)
	{
		ArrowGlyph->SetPointUp(bInPointUp);
	}
}

void UFishingTutorialPanelWidget::PlayGuideNudge(bool bInUpward)
{
	// 動いている最中に呼ばれたら最初からやり直す（遅れと先行が入れ替わったときは、もう一度押す）
	bGuideNudgeUpward = bInUpward;
	GuideNudgeAge = 0.0f;
}

void UFishingTutorialPanelWidget::CancelGuideNudge()
{
	GuideNudgeAge = -1.0f;
	ApplyGuideNudgeOffset(0.0f);
}

void UFishingTutorialPanelWidget::UpdateGuideNudge(float InDeltaTime)
{
	if (GuideNudgeAge < 0.0f)
	{
		return;
	}

	// 1. 経過から山形の推移量を出す（前半で押し出し、後半で元へ戻る。両端の速度が 0 の滑らかな動き）
	GuideNudgeAge += FMath::Max(InDeltaTime, 0.0f);
	const float Duration = FMath::Max(GuideNudgeSeconds, 0.01f);
	float Travel = 0.0f;
	if (GuideNudgeAge < Duration)
	{
		const float T = GuideNudgeAge / Duration;
		Travel = SmoothEase(T < 0.5f ? T * 2.0f : (1.0f - T) * 2.0f);
	}
	else
	{
		// 2. 戻り切ったら止める（以後は毎フレーム触らない）
		GuideNudgeAge = -1.0f;
	}

	// 3. 設計寸法基準の量を適用倍率で換算して掛ける
	ApplyGuideNudgeOffset(GuideNudgePixels * AppliedScale * Travel);
}

void UFishingTutorialPanelWidget::ApplyGuideNudgeOffset(float InPixels)
{
	if (FMath::IsNearlyEqual(InPixels, GuideNudgeOffsetPixels, 0.01f))
	{
		return;
	}
	GuideNudgeOffsetPixels = InPixels;

	// 基準位置（スロット）は変えず、描画上の平行移動だけで円と矢印を同じ量だけ動かす。
	// UMG の縦軸は上が負のため、上への押しは負の Y
	const FVector2D Translation(0.0f, bGuideNudgeUpward ? -InPixels : InPixels);
	if (ArrowBadge)
	{
		ArrowBadge->SetRenderTranslation(Translation);
	}
	if (ArrowGlyph)
	{
		ArrowGlyph->SetRenderTranslation(Translation);
	}
}

void UFishingTutorialPanelWidget::SetGaugeDisplayValue(float InRPM, bool bInActive)
{
	if (RpmGauge)
	{
		RpmGauge->SetTutorialDisplayValue(InRPM, bInActive);
	}
}

void UFishingTutorialPanelWidget::UseRealGaugeInput()
{
	if (RpmGauge)
	{
		RpmGauge->ClearTutorialDisplayValue();
	}
}

void UFishingTutorialPanelWidget::SetGaugeThresholds(float InMinRPM, float InMaxRPM)
{
	if (!RpmGauge)
	{
		return;
	}

	// 毎フレーム呼ばれるため、値が動いたときだけ回転計へ渡す
	if (FMath::IsNearlyEqual(InMinRPM, AppliedGaugeMinRPM, 0.01f) && FMath::IsNearlyEqual(InMaxRPM, AppliedGaugeMaxRPM, 0.01f))
	{
		return;
	}

	AppliedGaugeMinRPM = InMinRPM;
	AppliedGaugeMaxRPM = InMaxRPM;
	RpmGauge->SetTutorialThresholds(InMinRPM, InMaxRPM);
}

void UFishingTutorialPanelWidget::ResetGaugeNeedle()
{
	if (RpmGauge)
	{
		RpmGauge->ResetNeedle();
	}
}

void UFishingTutorialPanelWidget::SetPedalRotationInput(float InRPM, bool bInForward, bool bInActive)
{
	if (PedalTrainer)
	{
		PedalTrainer->SetRotationInput(InRPM, bInForward, bInActive);
	}
}

void UFishingTutorialPanelWidget::ResetPedalRotation()
{
	if (PedalTrainer)
	{
		PedalTrainer->ResetRotation();
	}
}

void UFishingTutorialPanelWidget::SetStreakDots(int32 InLitCount)
{
	if (InLitCount == LastStreakLit)
	{
		return;
	}
	LastStreakLit = InLitCount;

	if (StreakDotA)
	{
		StreakDotA->SetColorAndOpacity(InLitCount >= 1 ? StreakDotColor : StreakDotOffColor);
	}
	if (StreakDotB)
	{
		StreakDotB->SetColorAndOpacity(InLitCount >= 2 ? StreakDotColor : StreakDotOffColor);
	}
}

void UFishingTutorialPanelWidget::SetGaugeLabel(const FText& InText)
{
	if (!GaugeLabelText)
	{
		return;
	}

	if (!GaugeLabelText->GetText().EqualTo(InText))
	{
		GaugeLabelText->SetText(InText);
	}
	SetDynamicVisible(GaugeLabelText, bGaugeStageShown && !InText.IsEmpty());
}

void UFishingTutorialPanelWidget::SetModeBadge(bool bInShow, bool bInDemo, const FText& InText)
{
	// 現在の状態を覚えておく（描画寸法の変化でレイアウトやフォントを作り直しても、この状態で復元する）
	bModeBadgeVisible = bInShow;
	bModeBadgeDemo = bInDemo;

	if (ModeBadgeText && !InText.IsEmpty() && !ModeBadgeText->GetText().EqualTo(InText))
	{
		ModeBadgeText->SetText(InText);
	}

	// 色はモードで決まるため、ここで毎回決め直す（ApplyLayout／ApplyTextStyles と同じ色選びを使う）
	if (ModeBadgeBorder)
	{
		if (bDesignerLayout)
		{
			// Designer の Border：ブラシ形状（角丸・輪郭）はそのままに地色（Tint）だけ切り替えて設定し直す
			FSlateBrush BadgeBrush = ModeBadgeBorder->Background;
			BadgeBrush.TintColor = FSlateColor(ResolveModeBadgeBackgroundColor());
			ModeBadgeBorder->SetBrush(BadgeBrush);
		}
		else
		{
			ModeBadgeBorder->SetBrush(MakeRoundedBrush(ModeBadgeCornerRadius * AppliedScale, ResolveModeBadgeBackgroundColor(), FLinearColor::Transparent, 0.0f));
		}
	}
	if (ModeBadgeText)
	{
		ModeBadgeText->SetColorAndOpacity(FSlateColor(ResolveModeBadgeTextColor()));
	}
	SetDynamicVisible(ModeBadgeBorder, bInShow);
}

void UFishingTutorialPanelWidget::HideModeBadge()
{
	SetModeBadge(false, bModeBadgeDemo, ModeBadgeText ? ModeBadgeText->GetText() : FText::GetEmpty());
}

void UFishingTutorialPanelWidget::SetPromptCard(const FString& InCardKey, const FText& InHeadline, const FText& InSubtitle, ETutorialPromptTone InTone, bool bInTriggerBurst)
{
	if (!PromptCardRoot || !PromptHeadlineText || !PromptSubtitleText)
	{
		return;
	}

	// 同じカードの間は文字だけ差し替える（残り時間など）。識別子が変わったときだけ出現アニメを最初から再生する
	const bool bNewCard = !bPromptCardVisible || InCardKey != PromptCardKey;
	PromptCardKey = InCardKey;
	PromptTone = InTone;
	bPromptCardVisible = true;

	if (bNewCard)
	{
		PromptAge = 0.0f;
		if (IsEditorPreviewContext())
		{
			// エディタの預覧では AdvanceAnimation が進まないため、出現アニメを始めずに等倍・不透明で見せる
			PromptCardRoot->SetRenderOpacity(1.0f);
			PromptCardRoot->SetRenderScale(FVector2D(1.0f, 1.0f));
			PromptCardRoot->SetRenderTranslation(FVector2D(0.0f, 0.0f));
			bPromptTransformDirty = false;
		}
		else
		{
			// このフレームの描画で完全表示に見えないように、先頭の状態をここで確定させておく
			PromptCardRoot->SetRenderOpacity(0.0f);
			bPromptTransformDirty = true;
			if (bInTriggerBurst)
			{
				TriggerDotBurst();
			}
		}
	}

	if (!PromptHeadlineText->GetText().EqualTo(InHeadline))
	{
		PromptHeadlineText->SetText(InHeadline);
	}
	if (!PromptSubtitleText->GetText().EqualTo(InSubtitle))
	{
		PromptSubtitleText->SetText(InSubtitle);
	}
	PromptHeadlineText->SetColorAndOpacity(FSlateColor(ResolveToneColor(InTone)));
	SetDynamicVisible(PromptCardRoot, true);
}

void UFishingTutorialPanelWidget::HidePromptCard()
{
	bPromptCardVisible = false;
	PromptCardKey.Reset();
	SetDynamicVisible(PromptCardRoot, false);
}

void UFishingTutorialPanelWidget::TriggerDotBurst()
{
	DotBurstAge = 0.0f;

	UImage* Sparks[3] = { SparkDot1, SparkDot2, SparkDot3 };
	for (UImage* Spark : Sparks)
	{
		if (Spark)
		{
			Spark->SetColorAndOpacity(FLinearColor(SparkDotColor.R, SparkDotColor.G, SparkDotColor.B, 0.0f));
			Spark->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
}

// ==================== デザイナー預覧 ====================

void UFishingTutorialPanelWidget::ApplyPreviewSample(ETutorialPanelPreview InSample)
{
	// 進行ロジックには触らず、表示 I/F だけですべて消した状態から積み上げる（GameMode の表示指定が常に優先される）
	LastAppliedPreview = InSample;
	CancelGuideNudge();
	HidePromptCard();
	HideModeBadge();
	SetStageTitle(FText::GetEmpty());
	SetGaugeLabel(FText::GetEmpty());
	SetStreakDots(0);
	SetEndMarkers(false);
	SetTargetLine(false, 0.0f);
	SetDirectionArrow(false, true);
	ShowGaugeStage(false);
	ShowArmStage(false);
	SetGaugeDisplayValue(0.0f, false);

	// 散開円点は預覧では散らさない（AdvanceAnimation が進まないため）
	DotBurstAge = -1.0f;
	UImage* Sparks[3] = { SparkDot1, SparkDot2, SparkDot3 };
	for (UImage* Spark : Sparks)
	{
		if (Spark)
		{
			Spark->SetRenderTranslation(FVector2D::ZeroVector);
			Spark->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 文案は GameMode の既定値と同じ言い回しの見本（ローカライズ収集対象。ゲーム中は使わない）
	const FText DemoBadge = NSLOCTEXT("FishingTutorialPanel", "Preview.DemoBadge", "おてほん");
	const FText PracticeBadge = NSLOCTEXT("FishingTutorialPanel", "Preview.PracticeBadge", "きみの ばん");
	const FText GaugeLabel = NSLOCTEXT("FishingTutorialPanel", "Preview.GaugeLabel", "はやさ");

	switch (InSample)
	{
	case ETutorialPanelPreview::ReadyDemo:
		SetStageTitle(NSLOCTEXT("FishingTutorialPanel", "Preview.ReadyTitle", "じゅんびの れんしゅう"));
		ShowArmStage(true);
		SetTargetLine(true, 0.2f);
		SetArmDisplay(1.0f, true, 0.0f, false);
		SetModeBadge(true, true, DemoBadge);
		SetPromptCard(TEXT("PreviewReadyDemo"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.ReadyDemo.Headline", "おてほんを みよう"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.ReadyDemo.Subtitle", "てを ゆっくり おろすよ。"), ETutorialPromptTone::Neutral, false);
		break;

	case ETutorialPanelPreview::ReadyPractice:
		SetStageTitle(NSLOCTEXT("FishingTutorialPanel", "Preview.ReadyTitle", "じゅんびの れんしゅう"));
		ShowArmStage(true);
		SetTargetLine(true, 0.2f);
		SetArmDisplay(0.15f, true, 0.0f, false);
		SetModeBadge(true, false, PracticeBadge);
		SetPromptCard(TEXT("PreviewReadyPractice"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.Practice.Headline", "きみの ばん！"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.ReadyPractice.Subtitle", "てを おろして そのまま まってね。"), ETutorialPromptTone::Practice, false);
		break;

	case ETutorialPanelPreview::HandUpDownDemo:
		SetStageTitle(NSLOCTEXT("FishingTutorialPanel", "Preview.HandUpDownTitle", "てを あげたり おろしたり"));
		ShowArmStage(true);
		SetEndMarkers(true);
		SetArmDisplay(0.6f, true, 0.75f, true);
		SetDirectionArrow(true, true);
		SetModeBadge(true, true, DemoBadge);
		SetPromptCard(TEXT("PreviewHandUpDownDemo"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.HandUpDownDemo.Headline", "おてほんを みよう"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.HandUpDownDemo.Subtitle", "はせんに あわせて、てを あげて おろすよ。"), ETutorialPromptTone::Neutral, false);
		break;

	case ETutorialPanelPreview::HandUpDownNudge:
		SetStageTitle(NSLOCTEXT("FishingTutorialPanel", "Preview.HandUpDownTitle", "てを あげたり おろしたり"));
		ShowArmStage(true);
		SetEndMarkers(true);
		SetArmDisplay(0.3f, true, 0.6f, true);
		SetDirectionArrow(true, false);
		SetModeBadge(true, false, PracticeBadge);
		SetPromptCard(TEXT("PreviewHandUpDownNudge"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.HandUpDownNudge.Headline", "はせんに あわせよう。"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.HandUpDownNudge.Subtitle", "すこし はやく てを うごかそう。"), ETutorialPromptTone::Nudge, false);
		break;

	case ETutorialPanelPreview::ReelDemo:
		SetStageTitle(NSLOCTEXT("FishingTutorialPanel", "Preview.ReelTitle", "ペダルを こごう"));
		ShowGaugeStage(true);
		SetGaugeThresholds(20.0f, 50.0f);
		SetGaugeDisplayValue(35.0f, true);
		SetPedalRotationInput(30.0f, true, true);
		SetStreakDots(1);
		SetGaugeLabel(GaugeLabel);
		SetModeBadge(true, true, DemoBadge);
		SetPromptCard(TEXT("PreviewReelDemo"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.ReelDemo.Headline", "おてほんを みよう"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.ReelDemo.Subtitle", "はやさを きもちに あわせて こごうよ。"), ETutorialPromptTone::Neutral, false);
		break;

	case ETutorialPanelPreview::ReelPassed:
		SetStageTitle(NSLOCTEXT("FishingTutorialPanel", "Preview.ReelTitle", "ペダルを こごう"));
		ShowGaugeStage(true);
		SetGaugeThresholds(20.0f, 50.0f);
		SetGaugeDisplayValue(35.0f, true);
		SetStreakDots(2);
		SetGaugeLabel(GaugeLabel);
		SetPromptCard(TEXT("PreviewReelPassed"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.ReelPassed.Headline", "できた！"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.ReelPassed.Subtitle", "つぎは つりあげだよ。"), ETutorialPromptTone::Good, false);
		break;

	case ETutorialPanelPreview::CatchingPractice:
		SetStageTitle(NSLOCTEXT("FishingTutorialPanel", "Preview.CatchingTitle", "つりあげ"));
		ShowArmStage(true);
		SetTargetLine(true, 0.95f);
		SetArmDisplay(0.6f, true, 0.0f, false);
		SetDirectionArrow(true, true);
		SetModeBadge(true, false, PracticeBadge);
		SetPromptCard(TEXT("PreviewCatchingPractice"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.Practice.Headline", "きみの ばん！"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.CatchingPractice.Subtitle", "てを あたまより うえへ あげよう。"), ETutorialPromptTone::Practice, false);
		break;

	case ETutorialPanelPreview::DeviceWait:
		ShowArmStage(true);
		SetPromptCard(TEXT("PreviewDeviceWait"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.DeviceWait.Headline", "うでの センサーを たしかめてね。"),
			NSLOCTEXT("FishingTutorialPanel", "Preview.DeviceWait.Subtitle", "つながったら はじまるよ。"), ETutorialPromptTone::Device, false);
		break;

	case ETutorialPanelPreview::None:
	default:
		break;
	}
}